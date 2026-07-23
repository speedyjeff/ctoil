#pragma once

#include "..\..\ast.h"
#include "..\..\list.h"

typedef enum il_typeinfo_attributes_enum {
    // Bitmask flags: source qualifiers, IL storage category, and emitter-only state share one field.
    il_typeinfo_attributes_none = 0,
    il_typeinfo_attributes_static = 1,
    il_typeinfo_attributes_volatile = 2,
    il_typeinfo_attributes_const = 4,
    il_typeinfo_attributes_unsigned = 8,
    il_typeinfo_attributes_8bits = 16,
    il_typeinfo_attributes_16bits = 32,
    il_typeinfo_attributes_32bits = 64,
    il_typeinfo_attributes_64bits = 128,
    il_typeinfo_attributes_real = 256,
    il_typeinfo_attributes_char = 512,
    il_typeinfo_attributes_native_int = 1024,
    il_typeinfo_attributes_void = 2048,
    il_typeinfo_attributes_array = 4096,
    il_typeinfo_attributes_class = 8192,
    il_typeinfo_attributes_enum = 16384,
    il_typeinfo_attributes_union = 32768,
    il_typeinfo_attributes_delegate = 65536,
    il_typeinfo_attributes_string = 131072,
    il_typeinfo_attributes_auto = 262144,
    il_typeinfo_attributes_bitfield = 524288,
    il_typeinfo_attributes_has_body = 1048576,
    il_typeinfo_attributes_byref = 2097152
} il_typeinfo_attributes;

typedef enum il_typeinfo_kind_enum {
    il_typeinfo_kind_none = 0,
    il_typeinfo_kind_global = 1,
    il_typeinfo_kind_arg = 2,
    il_typeinfo_kind_local = 3,
    il_typeinfo_kind_field = 4,
    il_typeinfo_kind_label = 5,
    il_typeinfo_kind_builtin = 6
} il_typeinfo_kind;

typedef struct il_typeinfo_struct {
    // kind
    il_typeinfo_kind kind;

    // identifier for this type info
    char owner_name[256];
    int is_initialization_emitted;
    int is_il_keyword;

    // list of char* - alias' for this owner (eg. typedefs have short names)
    list* aliases;

    // type info
    il_typeinfo_attributes attributes;
    char short_type_name[4];  // e.g. i4, u2, ref
    char use_type_name[128];  // e.g. int32, class Foo, string
    char def_type_name[256];

    // field information (list of il_typeinfo*)
    // parameter information (list of il_typeinfo*)
    list* children; 

    // Individual dimension sizes for fixed-extent C arrays.
    // e.g. char[128][96] → dimensions={128,96}, dimension_count=2
    // Total element count is the product of all dimensions.
    // 0 dimension_count means unknown / VLA / pointer-decayed parameter array.
    int array_dimensions[8];
    int array_dimension_count;

    // Original C dereference count (pointer depth).  Used to distinguish
    // char* (deref=1, string dereference → character access) from
    // char** (deref=2, pointer-to-string dereference → no-op in IL).
    int source_dereference_count;
} il_typeinfo;

typedef struct il_typeinfo_collection_struct {
    // list of il_typeinfo*
    list* type_infos;
} il_typeinfo_collection;

il_typeinfo_collection* il_typeinfo_collection_create();
void il_typeinfo_collection_destroy(il_typeinfo_collection* collection);
void il_typeinfo_collection_add(il_typeinfo_collection* collection, il_typeinfo* typeinfo);
void il_typeinfo_collection_remove(il_typeinfo_collection* collection, il_typeinfo* typeinfo);

void il_typeinfo_destroy(il_typeinfo* typeinfo);
int il_typeinfo_array_element_count(const il_typeinfo* typeinfo);

// Creates new il_typeinfo instances from AST declarations or already-normalized IL names.
il_typeinfo* il_typeinfo_parse_variable_def(variable_def* variable, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types);
il_typeinfo* il_typeinfo_parse_type_def(type_def* type, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types);
il_typeinfo* il_typeinfo_parse_function_def(function_def* function, il_typeinfo_attributes initial_attributes, il_typeinfo_collection* types);
il_typeinfo* il_typeinfo_parse_label_by_name(char* name, char* value);
il_typeinfo* il_typeinfo_parse_il_typeinfo(il_typeinfo* type_info, char* name);
void slice_type_name_only(const char* type_name, char clean_type_name[], size_t length);

// search for an existing il_typeinfo and provides a reference
il_typeinfo* il_typeinfo_lookup(il_typeinfo_collection* typeinfos, char* name);
il_typeinfo* il_typeinfo_lookup_child(il_typeinfo* typeinfo, char* name);
il_typeinfo* il_typeinfo_lookup_by_expression(il_typeinfo_collection* types, expression_def* expr);
