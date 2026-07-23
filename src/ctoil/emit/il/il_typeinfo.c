#include "il_typeinfo.h"
#include "..\..\ast.h"
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "..\..\malloc_tracked.h"

static char il_typeinfo_warned_names[128][128] = { 0 };
static int il_typeinfo_warned_count = 0;

// helper functions

static int il_typeinfo_parse_positive_int_literal(const char* text) {
    // Only accepts positive compile-time array bounds; suffixes like U/L are ignored.
    unsigned int result = 0;
    int base = 10;
    int index = 0;
    int digits = 0;

    if (text == NULL || text[0] == '\0') {
        return 0;
    }

    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        index = 2;
    }

    while (text[index] != '\0') {
        char ch = text[index];
        int digit = -1;

        if (ch >= '0' && ch <= '9') {
            digit = ch - '0';
        }
        else if (base == 16 && ch >= 'a' && ch <= 'f') {
            digit = 10 + (ch - 'a');
        }
        else if (base == 16 && ch >= 'A' && ch <= 'F') {
            digit = 10 + (ch - 'A');
        }
        else if (digits > 0 && (ch == 'u' || ch == 'U' || ch == 'l' || ch == 'L')) {
            while (text[index] == 'u' || text[index] == 'U' || text[index] == 'l' || text[index] == 'L') {
                index++;
            }
            break;
        }
        else {
            return 0;
        }

        if (digit < 0 || digit >= base) {
            return 0;
        }

        result = (result * (unsigned int)base) + (unsigned int)digit;
        digits++;
        index++;
    }

    if (text[index] != '\0' || digits == 0 || result == 0 || result > 2147483647u) {
        return 0;
    }

    return (int)result;
}

il_typeinfo* il_typeinfo_create() {
    il_typeinfo* info = (il_typeinfo*)malloc(sizeof(il_typeinfo));
    if (info == NULL) return NULL;
    memset(info, 0, sizeof(il_typeinfo));
    return info;
}

void il_typeinfo_destroy(il_typeinfo* typeinfo) {
    if (typeinfo == NULL) return;

    // free the aliases
    if (typeinfo->aliases != NULL) {
        // free each alias
        for (int i = 0; i < typeinfo->aliases->length; i++) {
            char* alias = (char*)typeinfo->aliases->values[i];
            if (alias != NULL) {
                free(alias);
            }
        }
        list_destroy(typeinfo->aliases);
        typeinfo->aliases = NULL;
    }

    // free the children
    if (typeinfo->children != NULL) {
        // free each child
        for (int i = 0; i < typeinfo->children->length; i++) {
            il_typeinfo* child = (il_typeinfo*)typeinfo->children->values[i];
            if (child != NULL) {
                il_typeinfo_destroy(child);
            }
        }
        list_destroy(typeinfo->children);
        typeinfo->children = NULL;
    }

    // free the type info
    free(typeinfo);
}

int il_typeinfo_array_element_count(const il_typeinfo* typeinfo) {
    int count = 1;
    if (typeinfo == NULL || typeinfo->array_dimension_count <= 0) {
        return 0;
    }
    for (int i = 0; i < typeinfo->array_dimension_count; i++) {
        count *= typeinfo->array_dimensions[i];
    }
    return count;
}

static il_typeinfo* il_typeinfo_clone_leaf(il_typeinfo* source) {
    il_typeinfo* copy = NULL;

    if (source == NULL) {
        return NULL;
    }

    copy = il_typeinfo_create();
    if (copy == NULL) {
        return NULL;
    }

    // Children and aliases are intentionally not deep-copied; this is for member leaves.
    copy->kind = source->kind;
    copy->attributes = source->attributes;
    copy->is_initialization_emitted = source->is_initialization_emitted;
    copy->is_il_keyword = source->is_il_keyword;
    strcpy_s(copy->owner_name, sizeof(copy->owner_name), source->owner_name);
    strcpy_s(copy->short_type_name, sizeof(copy->short_type_name), source->short_type_name);
    strcpy_s(copy->use_type_name, sizeof(copy->use_type_name), source->use_type_name);
    strcpy_s(copy->def_type_name, sizeof(copy->def_type_name), source->def_type_name);
    copy->array_dimension_count = source->array_dimension_count;
    memcpy(copy->array_dimensions, source->array_dimensions, sizeof(source->array_dimensions));
    return copy;
}

il_typeinfo_collection* il_typeinfo_collection_create() {
    il_typeinfo_collection* collection = (il_typeinfo_collection*)malloc(sizeof(il_typeinfo_collection));
    if (collection == NULL) return NULL;
    collection->type_infos = list_create(10);
    if (collection->type_infos == NULL) {
        il_typeinfo_collection_destroy(collection);
        return NULL;
    }
    return collection;
}

void il_typeinfo_collection_destroy(il_typeinfo_collection* collection) {
    if (collection == NULL) return;

    // destroy each type info
    for (int i = 0; i < collection->type_infos->length; i++) {
        il_typeinfo* typeinfo = (il_typeinfo*)collection->type_infos->values[i];
        il_typeinfo_destroy(typeinfo);
    }

    // destroy the list
    list_destroy(collection->type_infos);
    free(collection);
}

// helpers

int is_il_keyword(char* name) {
    // check if this is one of the il keywords

    // a few il keywords require translation
    //  value : 'value'
    //  type : 'type'
    //  this : 'this'
    //  base : 'base'
    //  struct : 'struct'

    if (name == NULL || strlen(name) == 0) return 0;

    // check for keywords
    if (strcmp(name, "value") == 0) return 1;
    else if (strcmp(name, "type") == 0) return 1;
    else if (strcmp(name, "this") == 0) return 1;
    else if (strcmp(name, "base") == 0) return 1;
    else if (strcmp(name, "struct") == 0) return 1;
    else if (strcmp(name, "object") == 0) return 1;
    else if (strcmp(name, "method") == 0) return 1;
    else if (strcmp(name, "ret") == 0) return 1;
    else if (strcmp(name, "error") == 0) return 1;
    else if (strcmp(name, "array") == 0) return 1;
    else if (strcmp(name, "operator") == 0) return 1;
    else if (strcmp(name, "stream") == 0) return 1;
    else if (strcmp(name, "field") == 0) return 1;
    else if (strcmp(name, "init") == 0) return 1;
    else if (strcmp(name, "nested") == 0) return 1;
    else if (strcmp(name, "out") == 0) return 1;
    return 0;
}

void slice_type_name_only(const char* type_name, char clean_type_name[], size_t length) {
    // type names are "struct my_struct" so only want "my_struct"
    int source_idx = 0;

    if (clean_type_name == NULL || length == 0) {
        return;
    }

    clean_type_name[0] = '\0';

    if (type_name == NULL) {
        return;
    }

    while (type_name[source_idx] != '\0') {
        while (type_name[source_idx] != '\0' && isspace((unsigned char)type_name[source_idx])) {
            source_idx++;
        }

        if (strncmp(type_name + source_idx, "const ", 6) == 0) {
            source_idx += 6;
            continue;
        }
        if (strncmp(type_name + source_idx, "volatile ", 9) == 0) {
            source_idx += 9;
            continue;
        }

        break;
    }

    // check if this is struct, enum or union and remove
    if (strncmp(type_name + source_idx, "struct ", 7) == 0) {
        strcpy_s(clean_type_name, length, type_name + source_idx + 7);
    }
    else if (strncmp(type_name + source_idx, "enum ", 5) == 0) {
        strcpy_s(clean_type_name, length, type_name + source_idx + 5);
    }
    else if (strncmp(type_name + source_idx, "union ", 6) == 0) {
        strcpy_s(clean_type_name, length, type_name + source_idx + 6);
    }
    else if (strncmp(type_name + source_idx, "class ", 6) == 0) {
        strcpy_s(clean_type_name, length, type_name + source_idx + 6);
    }
    else if (strncmp(type_name + source_idx, "valuetype ", 10) == 0) {
        strcpy_s(clean_type_name, length, type_name + source_idx + 10);
    }
    else if (strcmp(type_name + source_idx, "struct") == 0 || strcmp(type_name + source_idx, "enum") == 0 || strcmp(type_name + source_idx, "union") == 0) {
        // no name
        clean_type_name[0] = '\0';
    }
    else {
        strcpy_s(clean_type_name, length, type_name + source_idx);
    }

    // remove array indices
    int bracket_pos = -1;
    for (int i = 0; clean_type_name[i] != '\0'; i++) {
        if (clean_type_name[i] == '[') {
            bracket_pos = i;
            break;
        }
    }
    if (bracket_pos >= 0) {
        clean_type_name[bracket_pos] = '\0';
    }
}

static int il_typeinfo_should_warn_once(const char* name) {
    if (name == NULL || name[0] == '\0') {
        return 0;
    }

    // Unknown PAL/source types can be seen many times; warn once to keep parity logs stable.
    for (int i = 0; i < il_typeinfo_warned_count; i++) {
        if (strcmp(il_typeinfo_warned_names[i], name) == 0) {
            return 0;
        }
    }

    if (il_typeinfo_warned_count < (int)(sizeof(il_typeinfo_warned_names) / sizeof(il_typeinfo_warned_names[0]))) {
        strcpy_s(
            il_typeinfo_warned_names[il_typeinfo_warned_count],
            sizeof(il_typeinfo_warned_names[il_typeinfo_warned_count]),
            name);
        il_typeinfo_warned_count++;
    }

    return 1;
}

// search

void il_typeinfo_collection_add(il_typeinfo_collection* collection, il_typeinfo* typeinfo) {
    if (collection == NULL || typeinfo == NULL) return;
    // add the type info to the collection
    if (list_add(collection->type_infos, typeinfo) != 0) {
        il_typeinfo_destroy(typeinfo);
    }
}

void il_typeinfo_collection_remove(il_typeinfo_collection* collection, il_typeinfo* typeinfo) {
    if (collection == NULL || typeinfo == NULL) return;

    // find the index of the type info
    for (int i = 0; i < collection->type_infos->length; i++) {
        if (collection->type_infos->values[i] == typeinfo) {
            // remove it from the list
            list_remove(collection->type_infos, i);
            return;
        }
    }
}

// todo - starting with a linear search, but should/can be better
il_typeinfo* il_typeinfo_lookup(il_typeinfo_collection* typeinfos, char* owner_name) {
    if (typeinfos == NULL || owner_name == NULL) return NULL;

    // Normalize lookup names so "struct Foo", "class Foo", and "Foo" hit the same entry.
    char clean_owner_name[128];
    slice_type_name_only(owner_name, clean_owner_name, sizeof(clean_owner_name));

    // search - do a lifo search (last in is the most fresh) (for continue labels)
    for (int i = typeinfos->type_infos->length - 1; i >= 0; i--) {
        il_typeinfo* typeinfo = (il_typeinfo*)typeinfos->type_infos->values[i];

        // check the owning name
        if (strcmp(typeinfo->owner_name, clean_owner_name) == 0) {
            // debug
            if (typeinfo->kind == il_typeinfo_kind_none) {
                printf("debug: found typeinfo with kind none: %s\n", typeinfo->owner_name);
            }
            return typeinfo;
        }

        // check the aliases
        if (typeinfo->aliases != NULL) {
            for (int j = 0; j < typeinfo->aliases->length; j++) {
                char* alias = (char*)typeinfo->aliases->values[j];
                char clean_alias[128];
                slice_type_name_only(alias, clean_alias, sizeof(clean_alias));
                if (strcmp(clean_alias, clean_owner_name) == 0) {
                    // debug
                    if (typeinfo->kind == il_typeinfo_kind_none) {
                        printf("debug: found typeinfo with kind none (alias): %s\n", alias);
                    }
                    return typeinfo;
                }
            }
        }
    }

    return NULL;
}

// todo - this is a linear search, should be better
il_typeinfo* il_typeinfo_lookup_child(il_typeinfo* typeinfo, char* name) {
    if (typeinfo == NULL || name == NULL) return NULL;

    // only consider the most significant portion of the type name
    char clean_owner_name[128];
    slice_type_name_only(name, clean_owner_name, sizeof(clean_owner_name));

    // search the children
    if (typeinfo->children != NULL) {
        for (int i = 0; i < typeinfo->children->length; i++) {
            il_typeinfo* child = (il_typeinfo*)typeinfo->children->values[i];
            if (strcmp(child->owner_name, clean_owner_name) == 0) {
                // debug
                if (child->kind == il_typeinfo_kind_none) {
                    printf("debug: found child with kind none: %s\n", child->owner_name);
                }
                return child;
            }
        }
    }

    return NULL;
}

static il_typeinfo* il_typeinfo_lookup_member_chain(il_typeinfo_collection* types, il_typeinfo* parent_info, expression_def* expr) {
    il_typeinfo* info = parent_info;
    expression_def* cursor = expr;

    // Walk expression trees like root->field.subfield and return the final field type.
    while (info != NULL && cursor != NULL) {
        if (cursor->operand != NULL && cursor->operand[0] != '\0') {
            il_typeinfo* child = il_typeinfo_lookup_child(info, cursor->operand);
            if (child == NULL) {
                return NULL;
            }
            info = child;
        }

        if (cursor->operator == NULL ||
            (strcmp(cursor->operator, ".") != 0 && strcmp(cursor->operator, "->") != 0)) {
            break;
        }

        cursor = cursor->right;
    }

    if (info != NULL &&
        (info->attributes & il_typeinfo_attributes_array) != 0 &&
        cursor != NULL &&
        cursor->array_details != NULL &&
        cursor->array_details->length > 0) {
        char indexed_type_name[128] = {0};
        il_typeinfo* indexed_type_info = NULL;

        strcpy_s(indexed_type_name, sizeof(indexed_type_name), info->use_type_name);
        int marker_pos = -1;
        int type_len = (int)strlen(indexed_type_name);
        for (int k = 0; k < type_len - 1; k++) {
            if (indexed_type_name[k] == '[' && indexed_type_name[k + 1] == ']') {
                marker_pos = k;
            }
        }

        if (marker_pos >= 0) {
            for (int k = marker_pos; k + 2 <= type_len; k++) {
                indexed_type_name[k] = indexed_type_name[k + 2];
            }
            // One subscript peels one array rank: T[][] indexed once becomes T[].
            indexed_type_info = il_typeinfo_lookup(types, indexed_type_name);
            if (indexed_type_info == NULL) {
                indexed_type_info = il_typeinfo_parse_il_typeinfo(NULL, indexed_type_name);
                if (indexed_type_info != NULL && types != NULL) {
                    il_typeinfo_collection_add(types, indexed_type_info);
                }
            }
            if (indexed_type_info != NULL) {
                info = indexed_type_info;
            }
        }
    }

    return info;
}


il_typeinfo* il_typeinfo_lookup_by_expression(il_typeinfo_collection* types, expression_def* expr) {
    il_typeinfo* info = NULL;

    if (expr == NULL) return NULL;

    // infer the type from the expression
    if (expr->kind == expression_kind_variable || 
        expr->kind == expression_kind_macro || 
        expr->kind == expression_kind_function ||
        expr->kind == expression_kind_cast) {
        info = il_typeinfo_lookup(types, expr->operand);
        if (info != NULL && expr->right != NULL) {
            il_typeinfo* member_info = il_typeinfo_lookup_member_chain(types, info, expr->right);
            if (member_info != NULL) {
                info = member_info;
            }
        }
        if (info != NULL &&
            (info->attributes & il_typeinfo_attributes_array) != 0 &&
            expr->array_details != NULL &&
            expr->array_details->length > 0) {
            char indexed_type_name[128] = {0};
            il_typeinfo* indexed_type_info = NULL;

            strcpy_s(indexed_type_name, sizeof(indexed_type_name), info->use_type_name);
            int marker_pos = -1;
            int type_len = (int)strlen(indexed_type_name);
            for (int k = 0; k < type_len - 1; k++) {
                if (indexed_type_name[k] == '[' && indexed_type_name[k + 1] == ']') {
                    marker_pos = k;
                }
            }

            if (marker_pos >= 0) {
                for (int k = marker_pos; k + 2 <= type_len; k++) {
                    indexed_type_name[k] = indexed_type_name[k + 2];
                }
                // il_typeinfo_lookup strips [] via slice_type_name_only, so
                // "char[]" would incorrectly match the "char" base type.
                // When the element is still an array, parse directly.
                if (strchr(indexed_type_name, '[') != NULL) {
                    indexed_type_info = il_typeinfo_parse_il_typeinfo(NULL, indexed_type_name);
                    if (indexed_type_info != NULL && types != NULL) {
                        il_typeinfo_collection_add(types, indexed_type_info);
                    }
                }
                else {
                    indexed_type_info = il_typeinfo_lookup(types, indexed_type_name);
                    if (indexed_type_info == NULL) {
                        indexed_type_info = il_typeinfo_parse_il_typeinfo(NULL, indexed_type_name);
                        if (indexed_type_info != NULL && types != NULL) {
                            il_typeinfo_collection_add(types, indexed_type_info);
                        }
                    }
                }
                if (indexed_type_info != NULL) {
                    return indexed_type_info;
                }
            }
        }

        return info;
    }
    else if (expr->kind == expression_kind_operator) {
        if (expr->operator != NULL && strcmp(expr->operator, ",") == 0 && expr->right != NULL) {
            return il_typeinfo_lookup_by_expression(types, expr->right);
        }

        if (expr->right != NULL) {
            il_typeinfo* parent_info = NULL;
            if (expr->left != NULL) {
                parent_info = il_typeinfo_lookup_by_expression(types, expr->left);
            }
            if (parent_info != NULL) {
                il_typeinfo* member_info = il_typeinfo_lookup_member_chain(types, parent_info, expr->right);
                if (member_info != NULL) {
                    return member_info;
                }
            }
            if (expr->operator != NULL &&
                (strcmp(expr->operator, ".") == 0 || strcmp(expr->operator, "->") == 0)) {
                return il_typeinfo_lookup_by_expression(types, expr->right);
            }
        }

        // left has the variable
        return il_typeinfo_lookup_by_expression(types, expr->left);
    }
    else if (expr->kind == expression_kind_constant_string) {
        // look up string
        return il_typeinfo_lookup(types, "string");
    }
    else if (expr->kind == expression_kind_constant_character) {
        // look up char
        return il_typeinfo_lookup(types, "char");
    }
    else if (expr->kind == expression_kind_constant_number) {
        // check if real - assume 32bit and signed (could do some math to try to determine these)
        if (expr->operand != NULL && strstr(expr->operand, ".") != NULL) {
            // look up float
            return il_typeinfo_lookup(types, "float32");
        }
        else {
            // look up int
            return il_typeinfo_lookup(types, "int32");
        }
    }

    return NULL;
}

// parse

il_typeinfo* il_typeinfo_parse_c_typeinfo_by_name(char* type_name, int dereference_count, list* array_sizes, il_typeinfo* info, il_typeinfo_collection* types) {
    // c to il type conversions
    //  byte : uint8
    //  short/unsigned short : int16/uint16
    //  int/unsigned int : int32/uint32
    //  long/unsigned long : int32/uint32
    //  long long/unsigned long long : int64/uint64
    //  float : float32
    //  double : float64
    //  char : char
    //  void : void
    //  <type>[*]+ : native int
    //  <type> (with array sizes) : <type>[<size1>, <size2>, ...]
    //  volatile : modreq([mscorlib]System.Runtime.CompilerServices.IsVolatile)
    //  static : static
    //  const : static literal
    //  struct : ''
    //  enum : ''
    //  extern : ''
    //  signed : ''
    //  size_t : uint64
    //  auto : infer the type from the expression
    //  const char* : string?
    //  register : ''
    //  inline/__inline/__forceinline : ''

    if (type_name == NULL || info == NULL) {
        if (info != NULL) il_typeinfo_destroy(info);
        return NULL;
    }

    // Normalize inline declarator syntax such as `int[]`, `int[5]`, and
    // function-pointer fragments before walking the type by spaces.
    char cleaned_type_name[256] = {0};
    int inline_array_dimensions = 0;
    int managed_pointer_array_dimensions = 0;
    int cleaned_index = 0;
    for (int i = 0; type_name[i] != '\0' && cleaned_index + 1 < (int)sizeof(cleaned_type_name); i++) {
        char ch = type_name[i];
        if (ch == '[') {
            inline_array_dimensions++;
            while (type_name[i] != '\0' && type_name[i] != ']') {
                i++;
            }
            cleaned_type_name[cleaned_index++] = ' ';
            continue;
        }
        if (ch == '(' || ch == ')' || ch == ',') {
            cleaned_type_name[cleaned_index++] = ' ';
            continue;
        }
        cleaned_type_name[cleaned_index++] = ch;
    }
    cleaned_type_name[cleaned_index] = '\0';

    // Walk through the original type name by spaces and translate/move into the IL type buffer.
    char* token = cleaned_type_name;
    int token_skip = 0;
    while (token != NULL && token[0] != '\0') {
        while (token[0] == ' ' || token[0] == '\t') {
            token++;
        }
        if (token[0] == '\0') {
            break;
        }

        // default is to skip 1 token (but some have multiple phrases part of the type)
        token_skip = 1;

        // type modifiers
        if (strncmp(token, "volatile", 8) == 0) {
            info->attributes |= il_typeinfo_attributes_volatile;
        }
        else if (strncmp(token, "static", 6) == 0) {
            info->attributes |= il_typeinfo_attributes_static;
        }
        else if (strncmp(token, "const", 5) == 0) {
            info->attributes |= il_typeinfo_attributes_const;
        }
        else if (strncmp(token, "struct", 6) == 0) {
            info->attributes |= il_typeinfo_attributes_class;
        } 
        else if (strncmp(token, "enum", 4) == 0) {
            info->attributes |= il_typeinfo_attributes_enum;
        } 
        else if (strncmp(token, "union", 5) == 0) {
            info->attributes |= il_typeinfo_attributes_union;
        } 
        else if (strncmp(token, "extern", 6) == 0) {
            // extern is not a type, but a modifier that is ignorable
        }
        else if (strncmp(token, "signed", 6) == 0) {
            // signed is not a type, but a modifier that is ignorable
        }
        else if (strncmp(token, "register", 8) == 0) {
            // register is not a type, but a modifier that is ignorable
        }
        else if (strncmp(token, "restrict", 8) == 0 ||
                 strncmp(token, "__restrict", 10) == 0 ||
                 strncmp(token, "__restrict__", 12) == 0) {
            // restrict is an aliasing hint, not a distinct type in IL
        }
        else if (strncmp(token, "inline", 6) == 0 ||
                 strncmp(token, "__inline", 8) == 0 ||
                 strncmp(token, "__forceinline", 13) == 0) {
            // inline is a codegen hint, not a type
        }
        else if (strncmp(token, "auto", 4) == 0) {
            // auto is not a type and needs to be inferred
            info->attributes |= il_typeinfo_attributes_auto;
            return info;
        }
        else if (token[0] == '*' || token[0] == '\0') {
            // pointer/function-pointer syntax is represented separately in the AST
        }
 
        // types
        else {
            // Pointer types to blittable types become native int after base-type parsing.
            if (strncmp(token, "byte", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int8");
                info->attributes |= il_typeinfo_attributes_8bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "unsigned char", 13) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint8");
                info->attributes |= il_typeinfo_attributes_8bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
                token_skip = 2;
            }
            else if (strncmp(token, "signed char", 11) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int8");
                info->attributes |= il_typeinfo_attributes_8bits;
                token_skip = 2;
            }
            else if (strncmp(token, "int8", 4) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int8");
                info->attributes |= il_typeinfo_attributes_8bits;
            }
            else if (strncmp(token, "uint8", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint8");
                info->attributes |= il_typeinfo_attributes_8bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "int16", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int16");
                info->attributes |= il_typeinfo_attributes_16bits;
            }
            else if (strncmp(token, "uint16", 6) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint16");
                info->attributes |= il_typeinfo_attributes_16bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "int32", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int32");
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "uint32", 6) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint32");
                info->attributes |= il_typeinfo_attributes_32bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "int64", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int64");
                info->attributes |= il_typeinfo_attributes_64bits;
            }
            else if (strncmp(token, "uint64", 6) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint64");
                info->attributes |= il_typeinfo_attributes_64bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "short", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int16");
                info->attributes |= il_typeinfo_attributes_16bits;
            }
            else if (strncmp(token, "unsigned short", 14) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint16");
                info->attributes |= il_typeinfo_attributes_16bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
                // skip the next 2 tokens
                token_skip = 2;
            }
            else if (strncmp(token, "int", 3) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int32");
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "unsigned int", 12) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint32");
                info->attributes |= il_typeinfo_attributes_32bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
                // skip the next 2 tokens
                token_skip = 2;
            }
            else if (strncmp(token, "long long", 9) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int64");
                info->attributes |= il_typeinfo_attributes_64bits;
                // skip the next 2 tokens
                token_skip = 2;
            }
            else if (strncmp(token, "unsigned long long", 18) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint64");
                info->attributes |= il_typeinfo_attributes_64bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
                // skip the next 3 tokens
                token_skip = 3;
            }
            else if (strncmp(token, "size_t", 7) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint64");
                info->attributes |= il_typeinfo_attributes_64bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
            }
            else if (strncmp(token, "errno_t", 8) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int32");
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "long", 4) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int32");
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "unsigned long", 14) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint32");
                info->attributes |= il_typeinfo_attributes_32bits;
                info->attributes |= il_typeinfo_attributes_unsigned;
                // skip the next 2 tokens
                token_skip = 2;
            }
            else if (strcmp(token, "unsigned") == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "uint32");
                info->attributes |= il_typeinfo_attributes_unsigned;
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "float", 5) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "r4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "float32");
                info->attributes |= il_typeinfo_attributes_real;
                info->attributes |= il_typeinfo_attributes_32bits;
            }
            else if (strncmp(token, "double", 6) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "r8");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "float64");
                info->attributes |= il_typeinfo_attributes_real;
                info->attributes |= il_typeinfo_attributes_64bits;
            }
            else if (strncmp(token, "object", 6) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "ref");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "object");
                info->attributes |= il_typeinfo_attributes_class;
            }
            else if (strncmp(token, "va_list", 7) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "ref");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "class CToilVarArgs");
                info->attributes |= il_typeinfo_attributes_class;
            }
            else if (strncmp(token, "_Bool", 5) == 0 ||
                     strncmp(token, "bool", 4) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "bool");
                info->attributes |= il_typeinfo_attributes_8bits;
            }
            else if (strncmp(token, "wchar_t", 7) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "u2");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "char");
                info->attributes |= il_typeinfo_attributes_char;
            }
            else if (strncmp(token, "char", 4) == 0) {
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "u2");
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "char");
                info->attributes |= il_typeinfo_attributes_char;
            }
            else if (strncmp(token, "void", 4) == 0) {
                strcpy_s(info->use_type_name, sizeof(info->use_type_name), "void");
                info->attributes |= il_typeinfo_attributes_void;
            }

            else {
                char clean_token[256] = { 0 };
                int explicit_class = 0;
                int explicit_valuetype = 0;

                if (strncmp(token, "class ", 6) == 0) {
                    explicit_class = 1;
                }
                else if (strncmp(token, "valuetype ", 10) == 0) {
                    explicit_valuetype = 1;
                }

                slice_type_name_only(token, clean_token, sizeof(clean_token));
#ifdef _WIN32
                const char* lookup_token = clean_token[0] != '\0' ? clean_token : token;
#else
                char lookup_token[256] = { 0 };
                if (clean_token[0] != '\0') {
                    strcpy_s(lookup_token, sizeof(lookup_token), clean_token);
                }
                else {
                    strcpy_s(lookup_token, sizeof(lookup_token), token);
                }
#endif

                // check if this is a valid type name (should not contain spaces)
                if ((strchr(token, ' ') != NULL || strchr(token, '\t') != NULL) &&
                    explicit_class == 0 &&
                    explicit_valuetype == 0) {
                    // invalid type name
                    fprintf(stderr, "err: invalid value type name '%s'\n", token);
                    il_typeinfo_destroy(info);
                    return NULL;
                }

                // Lookup the type to preserve typedef aliases and struct/enum attributes.
                il_typeinfo* type_info = il_typeinfo_lookup(types, (char*)lookup_token);

                // mark as a value type where token points to the type name
                if (type_info != NULL) {
                    // found the type info, copy the attributes
                    info->attributes |= type_info->attributes;
                    if (explicit_class != 0) {
                        info->attributes |= il_typeinfo_attributes_class;
                        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "class ");
                        strcat_s(info->use_type_name, sizeof(info->use_type_name), lookup_token);
                    }
                    else if (explicit_valuetype != 0) {
                        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "valuetype ");
                        strcat_s(info->use_type_name, sizeof(info->use_type_name), lookup_token);
                    }
                    else if (type_info->attributes & il_typeinfo_attributes_delegate) {
                        // Delegates are reference types in IL signatures, so nested
                        // function-pointer typedefs must carry the explicit class prefix.
                        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "class ");
                        strcat_s(info->use_type_name, sizeof(info->use_type_name), type_info->owner_name);
                    }
                    else {

                        strcpy_s(info->use_type_name, sizeof(info->use_type_name), type_info->use_type_name);
                    }
                } else {
                    // not found, so assume this is a custom type
                    if (il_typeinfo_should_warn_once(lookup_token) != 0) {
                        fprintf(stderr, "// warn: custom type '%s' not found, assuming class\n", lookup_token);
                    }
                    info->attributes |= il_typeinfo_attributes_class;
                    strcpy_s(info->use_type_name, sizeof(info->use_type_name), "class ");
                    strcat_s(info->use_type_name, sizeof(info->use_type_name), lookup_token);
                }

                // short types are ref
                strcpy_s(info->short_type_name, sizeof(info->short_type_name), "ref");
            }
        }

        // Move to the next token; multi-word C types adjust token_skip above.
        for(int i= 0; i < token_skip; i++) {
            token = strstr(token, " ");
            if (token == NULL || token[0] == '\0') break;
            else token++; // move past the space
        }
    }

    // check for a missing type (assume int32)
    if (strlen(info->use_type_name) == 0) {
        strcpy_s(info->short_type_name, sizeof(info->short_type_name), "i4");
        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "int32");
        info->attributes |= il_typeinfo_attributes_32bits;
    }

    // translate const char* (or char*) to string
    if (info->attributes & il_typeinfo_attributes_char &&
        dereference_count > 0) {
        strcpy_s(info->short_type_name, sizeof(info->short_type_name), "ref");
        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "string");

        // remove the char and const attribute
        info->attributes &= ~il_typeinfo_attributes_char;
        info->attributes &= ~il_typeinfo_attributes_const;

        // add string
        info->attributes |= il_typeinfo_attributes_string;
    }

    // In the managed IL backend, void-pointer storage is better represented as
    // object/object[] than as native int.  void* becomes plain object (for
    // generic-container returns like list_get), void** becomes object[], etc.
    if ((info->attributes & il_typeinfo_attributes_void) != 0 &&
        dereference_count >= 1) {
        strcpy_s(info->short_type_name, sizeof(info->short_type_name), "ref");
        strcpy_s(info->use_type_name, sizeof(info->use_type_name), "object");
        info->attributes &= ~il_typeinfo_attributes_void;
        info->attributes |= il_typeinfo_attributes_class;
        managed_pointer_array_dimensions = dereference_count - 1;
        dereference_count = 0;
    }

    // check if pointer type (only translate the first blittable type to native int)
    if (dereference_count > 0) {
        // translate blitable references to native int, but keep value type/class/string references intact
        if (info->attributes & il_typeinfo_attributes_class ||
            info->attributes & il_typeinfo_attributes_delegate ||
            info->attributes & il_typeinfo_attributes_string) {
            // this is a value type/class, so do not translate to native int
        } else {
            // translate to native int
            strcpy_s(info->use_type_name, sizeof(info->use_type_name), "native int");
            info->attributes |= il_typeinfo_attributes_native_int;
        }
    }

    // create the full type name
    // todo - need to handle if the buffer has insufficient length

    // modifiers
    if (info->attributes & il_typeinfo_attributes_static) strcat_s(info->def_type_name, sizeof(info->def_type_name), "static ");
    if (info->attributes & il_typeinfo_attributes_const) {
        // Do not emit initonly — ctoil initializes fields in helper __ctio_init
        // functions called from .cctor, not directly in .cctor/.ctor.  PEVerify
        // rejects initonly writes outside the constructor body itself.
    }

    // base type name
    if (info->attributes & il_typeinfo_attributes_native_int) {
        // native int is a pointer type
        strcat_s(info->def_type_name, sizeof(info->def_type_name), "native int");
    } else {
        // append the base type name as a reference type or blittable
        strcat_s(info->def_type_name, sizeof(info->def_type_name), info->use_type_name);
    }

    // array dimensions
    if ((array_sizes != NULL && array_sizes->length > 0) ||
        inline_array_dimensions > 0 ||
        managed_pointer_array_dimensions > 0) {
        // IL array signatures care about rank; fixed C sizes are retained separately for sizeof.
        int array_dimension_count = inline_array_dimensions + managed_pointer_array_dimensions;
        if (array_sizes != NULL && array_sizes->length > array_dimension_count) {
            array_dimension_count = array_sizes->length;
        }

        for (int i = 0; i < array_dimension_count; i++) {
            strcat_s(info->def_type_name, sizeof(info->def_type_name), "[]");
            strcat_s(info->use_type_name, sizeof(info->use_type_name), "[]");
        }
        info->attributes |= il_typeinfo_attributes_array;

        // compute the total number of elements as the product of all constant
        // dimensions; required for sizeof() lowering of fixed-extent arrays.
        // If any dimension is missing or non-constant, leave at 0 (unknown).
        if (array_sizes != NULL && array_sizes->length > 0) {
            int all_constant = 1;
            int dim_count = 0;
            int dims[8] = { 0 };
            for (int i = 0; i < array_sizes->length; i++) {
                expression_def* size = (expression_def*)array_sizes->values[i];
                if (size == NULL ||
                    (size->kind != expression_kind_constant &&
                     size->kind != expression_kind_constant_number) ||
                    size->operand == NULL ||
                    size->operand[0] == '\0') {
                    all_constant = 0;
                    break;
                }
                int value = il_typeinfo_parse_positive_int_literal(size->operand);
                if (value <= 0) {
                    all_constant = 0;
                    break;
                }
                if (dim_count < 8) {
                    dims[dim_count++] = value;
                }
            }
            if (all_constant) {
                info->array_dimension_count = dim_count;
                memcpy(info->array_dimensions, dims, sizeof(dims));
            }
        }
    }

    // space
    strcat_s(info->def_type_name, sizeof(info->def_type_name), " ");

    return info;
}

il_typeinfo* il_typeinfo_parse_variable_def(variable_def* variable, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types) {
    // translate valid c type name(s) into valid IL type name(s)
    if (variable == NULL) return NULL;

    // create the type info
    il_typeinfo* info = il_typeinfo_create();
    if (info == NULL) return NULL;

    // populate the type info
    info->attributes = initial_attributes;
    info->is_initialization_emitted = 0;
    info->is_il_keyword = is_il_keyword(variable->name);
    if (variable->name != NULL) strcpy_s(info->owner_name, sizeof(info->owner_name), variable->name);
    if (variable->assignment_operator != NULL && strcmp(variable->assignment_operator, ":") == 0) {
        info->attributes |= il_typeinfo_attributes_bitfield;
    }

    // parse the c type information into il type information
    info = il_typeinfo_parse_c_typeinfo_by_name(variable->type_name, variable->dereference_count, variable->array_sizes, info, types);

    if (info == NULL) return NULL;

    // preserve original dereference count for pointer-level disambiguation
    info->source_dereference_count = variable->dereference_count;

    // check if this is auto and need to infer the type from the initialization expression
    if (info->attributes & il_typeinfo_attributes_auto) {
        // cleanup this info
        il_typeinfo_destroy(info);
        info = NULL;

        // try to infer the type from the initialization expression
        il_typeinfo* reference_info = il_typeinfo_lookup_by_expression(types, variable->initialization_expression);

        if (reference_info != NULL) {
            // Copy the inferred IL shape while preserving this variable's own name.
            info = il_typeinfo_parse_il_typeinfo(reference_info, variable->name);
            info->is_il_keyword = is_il_keyword(variable->name);
        }
    }

    if (info != NULL &&
        info->children == NULL &&
        (info->attributes & (il_typeinfo_attributes_class | il_typeinfo_attributes_union | il_typeinfo_attributes_enum)) != 0 &&
        types != NULL) {
        il_typeinfo* referenced_type = il_typeinfo_lookup(types, info->use_type_name);
        if (referenced_type != NULL &&
            referenced_type != info &&
            referenced_type->children != NULL) {
            // Alias variables need field metadata copied so later member access can resolve.
            info->children = list_create(referenced_type->children->length > 0 ? referenced_type->children->length : 1);
            if (info->children != NULL) {
                for (int i = 0; i < referenced_type->children->length; i++) {
                    il_typeinfo* child = (il_typeinfo*)referenced_type->children->values[i];
                    il_typeinfo* child_copy = il_typeinfo_clone_leaf(child);
                    if (child_copy == NULL || list_add(info->children, child_copy) != 0) {
                        if (child_copy != NULL) {
                            il_typeinfo_destroy(child_copy);
                        }
                    }
                }
            }
        }
    }

    return info;
}

il_typeinfo* il_typeinfo_parse_type_def(type_def* type, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types) {
    if (type == NULL) return NULL;

    // create the type info
    il_typeinfo* info = il_typeinfo_create();
    if (info == NULL) return NULL;

    // set initial attributes
    char type_prefix[16] = {0};
    info->attributes = initial_attributes;
    if (type->kind & type_kind_struct) {
        info->attributes |= il_typeinfo_attributes_class;
        strcpy_s(type_prefix, sizeof(type_prefix), "class ");
    }
    else if (type->kind & type_kind_enum) {
        info->attributes |= il_typeinfo_attributes_enum;
        strcpy_s(type_prefix, sizeof(type_prefix), "valuetype ");
    }
    else if (type->kind & type_kind_union) {
        info->attributes |= il_typeinfo_attributes_union;
        info->attributes |= il_typeinfo_attributes_class;
        strcpy_s(type_prefix, sizeof(type_prefix), "class ");
    }

    // create the set of aliases
    variable_collection* names = type->names;
    info->aliases = list_create(2);
    // add the full_name if it exists
    if (type->full_name != NULL) {
        char clean_full_name[128];
        slice_type_name_only(type->full_name, clean_full_name, sizeof(clean_full_name));
        if (clean_full_name != NULL && strlen(clean_full_name) > 0) {
            int size = (int)strlen(clean_full_name) + sizeof(type_prefix) + 1;
            char* alias = (char*)malloc(size);
            if (alias != NULL) {
                strcpy_s(alias, size, type_prefix);
                strcat_s(alias, size, clean_full_name);
                if (list_add(info->aliases, alias) != 0) {
                    free(alias);
                }
            }
        }
    }
    while (names != NULL) {
        variable_def* var = names->variable;
        if (var != NULL && var->name != NULL) {
            int size = (int)strlen(var->name) + sizeof(type_prefix) + 1;
            char* alias = (char*)malloc(size);
            if (alias != NULL) {
                strcpy_s(alias, size, type_prefix);
                strcat_s(alias, size, var->name);
                if (list_add(info->aliases, alias) != 0) {
                    free(alias);
                }
            }
        }
        names = names->next;
    }

    // capture the owner and base type name
    if (info->aliases != NULL && info->aliases->length > 0) {
        // use the first alias as the owner name
        char* alias = list_get(info->aliases, 0);
        char clean_alias[128];
        slice_type_name_only(alias, clean_alias, sizeof(clean_alias));
        strcpy_s(info->owner_name, sizeof(info->owner_name), clean_alias);
        strcpy_s(info->def_type_name, sizeof(info->def_type_name), alias);
        strcpy_s(info->use_type_name, sizeof(info->use_type_name), alias);
    }

    // check if this is an il keyword
    info->is_il_keyword = is_il_keyword(info->owner_name);

    // register ourselves BEFORE parsing members. otherwise self-referential
    // member lookups (notably enum members whose type is the enum itself, or
    // struct fields of pointer-to-self type) fail and the member gets
    // permanently pinned to "assuming class" with the wrong attributes.
    if (types != NULL && info->owner_name[0] != '\0') {
        info->kind = il_typeinfo_kind_global;
        il_typeinfo_collection_add(types, info);
    }

    // parse the fields and add type information (recursively)
    info->children = list_create(10);
    variable_collection* members = type->members;
    while (members != NULL) {
        variable_def* variable = members->variable;
        if (variable != NULL) {
            il_typeinfo* child_info = il_typeinfo_parse_variable_def(variable, il_typeinfo_attributes_none, types);
            if (child_info != NULL) {
                child_info->kind = il_typeinfo_kind_field;
                if (list_add(info->children, child_info) != 0) {
                    il_typeinfo_destroy(child_info);
                }
            }
        }
        // advance
        members = members->next;
    }

    return info;
}

il_typeinfo* il_typeinfo_parse_function_def(function_def* function, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types) {
    if (function == NULL) return NULL;

    // create the type info
    il_typeinfo* info = il_typeinfo_create();
    if (info == NULL) return NULL;

    info->is_il_keyword = is_il_keyword(function->name);
    strcpy_s(info->owner_name, sizeof(info->owner_name), function->name);

    // parse the return type (remove a deference count for how C defines function pointers)
    info = il_typeinfo_parse_c_typeinfo_by_name(
        function->return_type, 
        (function->kind == function_kind_pointer ? function->return_dereference_count - 1 : function->return_dereference_count), 
        NULL, // array sizes
        info, 
        types);

    // special for function pointers
    if (info == NULL) return NULL;
    info->attributes |= initial_attributes;
    if (function->kind & function_kind_pointer) {
        info->attributes |= il_typeinfo_attributes_delegate;
    }
    if ((function->kind & function_kind_with_body) != 0) {
        info->attributes |= il_typeinfo_attributes_has_body;
    }

    // parse the parameter type information
    info->children = list_create(10);
    variable_collection* parameters = function->parameters;

    // Pre-scan: detect if this function is variadic (has ... parameter).
    // Variadic functions (printf, fprintf, etc.) should keep string params since
    // they never modify the format string buffer.
    int is_variadic_function = 0;
    {
        variable_collection* scan = parameters;
        while (scan != NULL) {
            if (scan->variable != NULL && scan->variable->kind == variable_kind_varargs) {
                is_variadic_function = 1;
                break;
            }
            scan = scan->next;
        }
    }

    while (parameters != NULL) {
        variable_def* variable = parameters->variable;
        if (variable != NULL) {
            il_typeinfo* child_info = NULL;

            if (variable->kind == variable_kind_varargs) {
                child_info = il_typeinfo_parse_il_typeinfo(NULL, "object[]");
                if (child_info != NULL) {
                    strcpy_s(child_info->owner_name, sizeof(child_info->owner_name), "__ctoil_varargs");
                }
            }
            else {
                // parse the parameter type information
                child_info = il_typeinfo_parse_variable_def(variable, il_typeinfo_attributes_none, types);
            }

            if (child_info != NULL) {
                child_info->kind = il_typeinfo_kind_arg;

                // Non-const char* parameters become char[] (mutable array) rather than string (immutable).
                // Note: const is stripped during char*→string mapping, so check original type_name.
                // Exclude string[] (char* argv[] arrays) since those are arrays of strings.
                // Exclude variadic functions (printf, etc.) — they never modify their format string.
                // Exclude char** (dereference_count >= 2) — those are byref string.
                if ((child_info->attributes & il_typeinfo_attributes_string) != 0 &&
                    (child_info->attributes & il_typeinfo_attributes_byref) == 0 &&
                    (child_info->attributes & il_typeinfo_attributes_array) == 0 &&
                    is_variadic_function == 0 &&
                    variable->dereference_count < 2 &&
                    (variable->type_name == NULL || strstr(variable->type_name, "const") == NULL)) {
                    child_info->attributes &= ~il_typeinfo_attributes_string;
                    child_info->attributes |= il_typeinfo_attributes_char | il_typeinfo_attributes_array;
                    strcpy_s(child_info->use_type_name, sizeof(child_info->use_type_name), "char[]");
                    strcpy_s(child_info->short_type_name, sizeof(child_info->short_type_name), "u2");
                }
                // Detect T** on managed types: in IL this is a byref (managed pointer to ref)
                if (variable->dereference_count == 2 &&
                    (child_info->attributes & (il_typeinfo_attributes_class | il_typeinfo_attributes_delegate | il_typeinfo_attributes_string)) != 0) {
                    child_info->attributes |= il_typeinfo_attributes_byref;
                }
                if (list_add(info->children, child_info) != 0) {
                    il_typeinfo_destroy(child_info);
                }
            }
        }
        // advance
        parameters = parameters->next;
    }

    return info;
}

il_typeinfo* il_typeinfo_parse_label_by_name(char* name, char* value) {
    // continues, etc. need a place to jump too, this creates a type info that can be looked up
    if (name == NULL || value == NULL) return NULL;
    il_typeinfo* info = il_typeinfo_create();
    if (info == NULL) return NULL;
    // set the owner name and use type name
    info->kind = il_typeinfo_kind_label;
    strcpy_s(info->owner_name, sizeof(info->owner_name), name);
    strcpy_s(info->use_type_name, sizeof(info->use_type_name), value);
    return info;
}

il_typeinfo* il_typeinfo_parse_il_typeinfo(il_typeinfo* type_info, char* name) {
    if (name == NULL) return NULL;

    // create a new type info
    il_typeinfo*  new_info = il_typeinfo_create();
    if (new_info == NULL) return NULL;

    // set details
    strcpy_s(new_info->owner_name, sizeof(new_info->owner_name), name);
    new_info->kind = il_typeinfo_kind_builtin;

    // copy over the type information
    if (type_info != NULL) {
        // only capture the type size information (and basic type information)
        new_info->attributes = type_info->attributes & (
                                    il_typeinfo_attributes_unsigned |
                                    il_typeinfo_attributes_8bits | 
                                    il_typeinfo_attributes_16bits | 
                                    il_typeinfo_attributes_32bits | 
                                    il_typeinfo_attributes_64bits | 
                                    il_typeinfo_attributes_real |
                                    il_typeinfo_attributes_char |
                                    il_typeinfo_attributes_string);
        strcpy_s(new_info->use_type_name, sizeof(new_info->use_type_name), type_info->use_type_name);
        strcpy_s(new_info->def_type_name, sizeof(new_info->def_type_name), type_info->use_type_name);
        strcpy_s(new_info->short_type_name, sizeof(new_info->short_type_name), type_info->short_type_name);
    }
    else {
        // handle IL-native type names that are not valid C type names
        if (strcmp(name, "native int") == 0) {
            strcpy_s(new_info->use_type_name, sizeof(new_info->use_type_name), "native int");
            strcpy_s(new_info->def_type_name, sizeof(new_info->def_type_name), "native int");
            strcpy_s(new_info->short_type_name, sizeof(new_info->short_type_name), "i");
            new_info->attributes |= il_typeinfo_attributes_native_int;
            return new_info;
        }

        // Generate type_info by reusing the C-name parser; this keeps built-ins and aliases consistent.
        int dereference_count = 0;
        if (strstr(name, "*") != 0) dereference_count++;
        new_info = il_typeinfo_parse_c_typeinfo_by_name(name, dereference_count, NULL, new_info, NULL);

        // not able to parse
        if (new_info == NULL)  return NULL;

        // check if auto and fail
        if (new_info->attributes & il_typeinfo_attributes_auto) {
            il_typeinfo_destroy(new_info);
            return NULL;
        }
    }

    return new_info;
}
