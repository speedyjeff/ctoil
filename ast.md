# AST Reference

This document describes the Abstract Syntax Tree produced by the `ctoil` parser.
The AST is defined in [`src/ctoil/ast.h`](src/ctoil/ast.h) and constructed by the
semanticizer in [`src/ctoil/semanticizer.c`](src/ctoil/semanticizer.c).

---

## Overview

The compiler pipeline is:

```
C source → Tokenizer → Semanticizer → AST → Emitter (C or IL)
```

The tokenizer produces a flat stream of tokens. The semanticizer consumes tokens,
builds partial declarations, and assembles them into a tree of AST nodes. The
emitter walks the AST to produce output.

### Node Hierarchy

```
semanticizer_context
 ├── all_types       →  list of type_def*
 ├── all_variables   →  list of variable_def*
 └── all_functions   →  list of function_def*
                          └── basic_blocks  →  list of basic_block*
                                ├── variable_collection* (declarations)
                                ├── expression_def*      (expressions, returns)
                                ├── type_def*            (local types)
                                ├── function_def*        (nested functions)
                                └── if/while/for bodies  →  list of basic_block*
```

---

## Core Node Types

### `expression_def` — Expressions

Every C expression is represented as a binary tree of `expression_def` nodes.
Leaf nodes carry an `operand` string (an identifier, constant, or type name).
Internal nodes carry an `operator` string and point to `left`/`right` subtrees.

```c
typedef struct expression_def_struct {
    expression_kind kind;

    char* operand;                            // leaf value: name, literal, or type
    expression_operand_modifier modifier;     // unary modifiers (bitmask)
    int dereference_count;                    // pointer depth for the operand
    int cast_dereference_count;               // pointer depth for cast type

    list* function_parameters;                // list of expression_def* (call args)
    list* array_details;                      // list of expression_def* (indices)

    char* operator;                           // binary/ternary operator string
    struct expression_def_struct* left;       // left operand or true branch
    struct expression_def_struct* right;      // right operand or false branch
} expression_def;
```

#### Expression Kinds

| Value | Name | Description |
|-------|------|-------------|
| 0 | `expression_kind_none` | Uninitialized |
| 4 | `expression_kind_constant` | Parent flag for constants (test with `& 4`) |
| 5 | `expression_kind_constant_number` | Numeric literal (`42`, `0xFF`, `3.14`) |
| 6 | `expression_kind_constant_string` | String literal (`"hello"`) |
| 7 | `expression_kind_constant_character` | Character literal (`'a'`) |
| 8 | `expression_kind_function` | Function call — `operand` is the callee name, `function_parameters` holds the argument list |
| 16 | `expression_kind_variable` | Variable reference — `operand` is the variable name |
| 32 | `expression_kind_array_initialization` | Array/struct initializer `{ 1, 2, 3 }` |
| 64 | `expression_kind_cast` | Type cast — `operand` is the target type name |
| 128 | `expression_kind_operator` | Binary or ternary operator — `operator` holds the operator text, `left`/`right` hold operands |
| 256 | `expression_kind_compound_expression` | Compound expression (parenthesized group) |
| 512 | `expression_kind_macro` | Preprocessor macro expansion |

#### Expression Operand Modifiers

Unary operators are encoded as a bitmask on the operand they modify. Multiple
modifiers can be combined (e.g., `!*ptr` has both `dereference` and `not`).

| Bit | Flag | C Syntax |
|-----|------|----------|
| 0 | `dereference` | `*p` |
| 1 | `not` | `!x` |
| 2 | `bitwise_not` | `~x` |
| 3 | `pre_increment` | `++x` |
| 4 | `pre_decrement` | `--x` |
| 5 | `post_increment` | `x++` |
| 6 | `post_decrement` | `x--` |
| 7 | `addressof` | `&x` |
| 9 | `boolean_cast` | `!!x` |
| 10 | `cast_dereference` | `*(type*)x` |
| 11 | `negate` | `-x` |

#### Expression Tree Examples

**Simple binary: `a + b`**
```
operator("+")
 ├── left:  variable("a")
 └── right: variable("b")
```

**Ternary: `x ? y : z`**
```
operator("?")
 ├── left:  variable("x")       ← condition
 └── right: operator(":")
              ├── left:  variable("y")   ← true branch
              └── right: variable("z")   ← false branch
```

**Function call: `foo(1, a + b)`**
```
function("foo")
 └── function_parameters:
       [0] constant_number("1")
       [1] operator("+")
             ├── left:  variable("a")
             └── right: variable("b")
```

**Array index: `arr[i][j]`**
```
variable("arr")
 └── array_details:
       [0] variable("i")
       [1] variable("j")
```

**Cast: `(int)x`**
```
cast("int")
 └── left: variable("x")
```

**Member access: `a->b.c`**

Member access uses the `.` and `->` operators as binary operator nodes:

```
operator(".")
 ├── left:  operator("->")
 │            ├── left:  variable("a")
 │            └── right: variable("b")
 └── right: variable("c")
```

**Compound assignment: `a += 5`**
```
operator("+=")
 ├── left:  variable("a")
 └── right: constant_number("5")
```

---

### `variable_def` — Variable Declarations

Represents a single variable, parameter, or `#define` macro.

```c
typedef struct variable_def_struct {
    variable_kind kind;
    char* name;                              // identifier
    char* type_name;                         // type string ("int", "struct foo", etc.)
    int dereference_count;                   // pointer depth: 0=value, 1=*, 2=**, ...
    list* array_sizes;                       // list of expression_def* (dimension sizes)
    char* assignment_operator;               // "=", "+=", etc. (NULL if uninitialized)
    expression_def* initialization_expression;
} variable_def;
```

#### Variable Kinds

| Value | Name | Description |
|-------|------|-------------|
| 0 | `variable_kind_none` | Uninitialized |
| 1 | `variable_kind_variable` | Regular variable |
| 2 | `variable_kind_array_variable` | Array variable (has `array_sizes`) |
| 4 | `variable_kind_define` | Preprocessor `#define` constant |
| 8 | `variable_kind_varargs` | Variadic `...` parameter |

#### Examples

**`int x = 5;`**
```
variable_def {
    kind: variable_kind_variable
    name: "x"
    type_name: "int"
    dereference_count: 0
    assignment_operator: "="
    initialization_expression: constant_number("5")
}
```

**`char** argv`**
```
variable_def {
    kind: variable_kind_variable
    name: "argv"
    type_name: "char"
    dereference_count: 2
}
```

**`int arr[10][20]`**
```
variable_def {
    kind: variable_kind_array_variable
    name: "arr"
    type_name: "int"
    array_sizes: [constant_number("10"), constant_number("20")]
}
```

---

### `variable_collection` — Linked Variable Lists

A singly-linked list that groups variables. Used for function parameters, struct
members, and multi-declaration statements.

```c
typedef struct variable_collection_struct {
    variable_def* variable;
    int slot_number;                         // union slot (shared slot = union members)
    struct variable_collection_struct* next;
} variable_collection;
```

For a struct, each member is a node in the chain. For a union, members that share
storage have the same `slot_number`.

**`int a, b, c;`** produces a three-node chain:

```
variable_collection("a") → variable_collection("b") → variable_collection("c") → NULL
```

---

### `type_def` — Type Definitions

Represents `struct`, `union`, `enum`, or a `typedef` alias.

```c
typedef struct type_def_struct {
    type_kind kind;
    variable_collection* names;              // typedef aliases (short names)
    char* full_name;                         // canonical name ("struct foo")
    variable_collection* members;            // struct/union members (linked list)
} type_def;
```

#### Type Kinds

| Value | Name | Description |
|-------|------|-------------|
| 0 | `type_kind_none` | Uninitialized |
| 1 | `type_kind_struct` | `struct` |
| 2 | `type_kind_union` | `union` |
| 4 | `type_kind_enum` | `enum` |
| 8 | `type_kind_inner_type` | Type alias or nested type |

#### Example

**`typedef struct point { int x; int y; } Point;`**

```
type_def {
    kind: type_kind_struct
    full_name: "struct point"
    names: variable_collection("Point") → NULL
    members: variable_collection("x", int) → variable_collection("y", int) → NULL
}
```

For enums, each enumerator is stored as a member with its value as the
initialization expression:

**`enum color { RED = 0, GREEN = 1, BLUE = 2 };`**

```
type_def {
    kind: type_kind_enum
    full_name: "enum color"
    members: variable_collection("RED", init=0)
           → variable_collection("GREEN", init=1)
           → variable_collection("BLUE", init=2)
           → NULL
}
```

---

### `function_def` — Function Definitions

Represents a function declaration or definition.

```c
typedef struct function_def_struct {
    function_kind kind;
    char* return_type;                       // return type string
    int return_dereference_count;            // pointer depth of return type
    char* name;                              // function name
    variable_collection* parameters;         // parameter list (linked list)
    list* basic_blocks;                      // function body (list of basic_block*)
} function_def;
```

#### Function Kinds

| Value | Name | Description |
|-------|------|-------------|
| 0 | `function_kind_none` | Uninitialized |
| 1 | `function_kind_definition` | Forward declaration only |
| 2 | `function_kind_pointer` | Function pointer typedef |
| 4 | `function_kind_with_body` | Full definition with body |

A function with a body has `kind = function_kind_definition | function_kind_with_body` (value 5).

#### Example

**`int add(int a, int b) { return a + b; }`**

```
function_def {
    kind: function_kind_definition | function_kind_with_body
    return_type: "int"
    return_dereference_count: 0
    name: "add"
    parameters: variable_collection("a", int) → variable_collection("b", int) → NULL
    basic_blocks: [
        basic_block(return, expression: operator("+", variable("a"), variable("b")))
    ]
}
```

---

### `basic_block` — Statements and Control Flow

The fundamental unit of the function body. Each basic block represents one
statement or control-flow construct. A function body is a flat `list` of
basic blocks; nesting (if/else, loops) is expressed through sub-lists within
the block.

```c
typedef struct basic_block_struct {
    basic_block_kind kind;

    // Payload — only the field matching `kind` is populated:
    variable_collection* variable;           // kind = variable
    expression_def* expression;              // kind = expression or return
    type_def* type;                          // kind = type
    function_def* function;                  // kind = function

    char* goto_label;                        // kind = goto_source or goto_destination
    char* comment;                           // any kind (attached comment text)

    // Control flow:
    expression_def* if_expression;           // kind = if
    int is_else_if;                          // true when this is an else-if chain
    list* if_true_body;                      // list of basic_block*
    list* if_false_body;                     // list of basic_block*

    int scope_level;                         // for bare `{ }` blocks

    variable_collection* loop_initialization; // kind = for (init clause)
    expression_def* loop_expression;         // kind = while, do_while, for (condition)
    list* loop_body;                         // list of basic_block*
} basic_block;
```

#### Basic Block Kinds

| Value | Name | C Construct |
|-------|------|-------------|
| 1 | `basic_block_kind_variable` | `int x = 5;` |
| 2 | `basic_block_kind_expression` | `foo();` or `a = b + c;` |
| 4 | `basic_block_kind_type` | `struct` / `union` / `enum` definition |
| 8 | `basic_block_kind_function` | Nested function definition |
| 16 | `basic_block_kind_return` | `return expr;` |
| 32 | `basic_block_kind_break` | `break;` |
| 64 | `basic_block_kind_continue` | `continue;` |
| 128 | `basic_block_kind_goto_source` | `goto label;` |
| 256 | `basic_block_kind_goto_destination` | `label:` |
| 512 | `basic_block_kind_if` | `if (...) { } else { }` |
| 1024 | `basic_block_kind_while` | `while (...) { }` |
| 2048 | `basic_block_kind_do_while` | `do { } while (...);` |
| 4096 | `basic_block_kind_for` | `for (...; ...; ...) { }` |
| 8192 | `basic_block_kind_scopechange` | Bare `{ }` block |
| 16384 | `basic_block_kind_comment` | Standalone comment |

#### Control Flow Nesting

Control flow is expressed through sub-lists inside a basic block. This keeps
the top-level list flat while encoding arbitrary nesting:

```
function basic_blocks:
  [0] basic_block(variable, "int sum = 0")
  [1] basic_block(for)
        ├── loop_initialization: variable_collection("int i = 0")
        ├── loop_expression: operator("<", variable("i"), constant("10"))
        └── loop_body:
              [0] basic_block(if)
              │     ├── if_expression: operator("==", ...)
              │     ├── if_true_body:
              │     │     [0] basic_block(continue)
              │     └── if_false_body: NULL
              [1] basic_block(expression, "sum += i")
  [2] basic_block(return, variable("sum"))
```

#### Switch Statements

Switch is represented as a chain of `basic_block_kind_if` blocks. Each `case`
becomes an if-comparison and `default` becomes the final else:

```c
switch (x) {
    case 1: return 10;
    case 2: return 20;
    default: return -1;
}
```

```
basic_block(if)
  ├── if_expression: operator("==", variable("x"), constant("1"))
  ├── if_true_body: [basic_block(return, constant("10"))]
  └── if_false_body:
        [basic_block(if)
          ├── if_expression: operator("==", variable("x"), constant("2"))
          ├── if_true_body: [basic_block(return, constant("20"))]
          └── if_false_body: [basic_block(return, constant("-1"))]]
```

---

## Supporting Types

### `list` — Generic Dynamic Array

A resizable array of `void*` pointers used throughout the AST.

```c
typedef struct list_struct {
    int length;
    int capacity;
    void** values;
    int internal_capacity_increment;
} list;
```

| Function | Description |
|----------|-------------|
| `list_create(int capacity)` | Allocate a new list |
| `list_destroy(list* lst)` | Free the list (does not free elements) |
| `list_add(list* lst, void* value)` | Append an element; returns 0 on success |
| `list_get(const list* lst, int index)` | Get element by index (must cast result) |
| `list_remove(list* lst, int index)` | Remove element at index |
| `list_length(const list* lst)` | Return element count |

### `partial_declaration` — Intermediate Parse State

Used by the semanticizer to classify a token sequence before building AST
nodes. Partial declarations are consumed during parsing and their data is
transferred into `variable_def`, `type_def`, or `function_def` nodes.

```c
typedef struct partial_declaration_struct {
    int dereference_count;
    int has_struct;
    int has_union;
    int has_enum;
    int is_function;
    char type_name[MAX_FULL_NAME_LENGTH];
    char variable_name[MAX_FULL_NAME_LENGTH];
    char operator[MAX_FULL_NAME_LENGTH];
} partial_declaration;
```

Partial declaration types drive the semanticizer state machine:

| Type | C Construct |
|------|-------------|
| `type` | `struct` / `union` / `enum` keyword |
| `variable` | Variable declaration |
| `expression` | Expression statement |
| `function_or_pointer` | Function or function pointer (ambiguous) |
| `function_pointer` | Explicit function pointer |
| `if` / `else` | If statement / else clause |
| `do` / `while` / `for` | Loop constructs |
| `switch` / `case` | Switch statement |
| `break` / `continue` | Loop control |
| `return` | Return statement |
| `goto` / `label` | Goto statement / label |

---

## Token Types

The tokenizer produces a stream of `tokenizer_token` values. Each token has a
`tokens` enum type and the raw source text. Tokens relevant to AST construction:

| Token | Value | Description |
|-------|-------|-------------|
| `IDENTIFIER` | 1 | Names: variables, types, functions |
| `PRE_PROCESSOR` | 2 | `#include`, `#define`, `#ifdef`, etc. |
| `NUMBER_CONSTANT` | 3 | `42`, `0xFF`, `0b10`, `3.14` |
| `STRING_CONSTANT` | 4 | `"hello"` |
| `CHAR_CONSTANT` | 5 | `'a'` |
| `LEFT_PARAM` / `RIGHT_PARAM` | 7 / 6 | `(` / `)` |
| `LEFT_CURLYBRACE` / `RIGHT_CURLYBRACE` | 9 / 8 | `{` / `}` |
| `LEFT_BRACKET` / `RIGHT_BRACKET` | 11 / 10 | `[` / `]` |
| `ASTERISK` | 12 | `*` (pointer or multiply — context-dependent) |
| `SEMICOLON` | 13 | `;` |
| `COMMA` | 14 | `,` |
| `COLON` | 15 | `:` |
| `ASSIGNMENT` | 16 | `=`, `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `^=`, `\|=`, `>>=`, `<<=` |
| `OPERATOR` | 17 | `+`, `-`, `/`, `%`, `++`, `--`, `&&`, `\|\|`, `&`, `\|`, `^`, `~`, `!`, `<`, `>`, `<=`, `>=`, `==`, `!=`, `<<`, `>>` |
| `DEREFERENCE` | 18 | `->` |
| `DOTREFERENCE` | 19 | `.` |
| `ELLIPSIS` | 52 | `...` |
| `KEYWORD_*` | 20–51 | C keywords (`auto`, `break`, `case`, ..., `while`) |
| `START_OF_FILE` | 1023 | Sentinel at stream start |
| `END_OF_FILE` | 1024 | Sentinel at stream end |

---

## Operator Precedence

The expression parser respects standard C operator precedence. Higher numbers
bind tighter:

| Level | Operators | Associativity |
|-------|-----------|---------------|
| 140 | `.` `->` | Left |
| 130 | `*` `/` `%` | Left |
| 120 | `+` `-` | Left |
| 110 | `<<` `>>` | Left |
| 100 | `<` `<=` `>` `>=` | Left |
| 90 | `==` `!=` | Left |
| 80 | `&` | Left |
| 70 | `^` | Left |
| 60 | `\|` | Left |
| 50 | `&&` | Left |
| 40 | `\|\|` | Left |
| 30 | `?` `:` | Right |
| 20 | `=` `+=` `-=` `*=` `/=` `%=` `&=` `^=` `\|=` `>>=` `<<=` | Right |
| 10 | `,` | Left |

The parser builds a flat left-recursive tree and then calls
`expression_rebalance_precedence()` to rotate nodes so that higher-precedence
operators are closer to the leaves.

---

## Memory Management

Every AST node type has a matching factory and destructor:

| Type | Create | Destroy |
|------|--------|---------|
| `expression_def` | `expression_def_create()` | `expression_def_destroy(expr)` |
| `variable_def` | `variable_def_create()` | `variable_def_destroy(var)` |
| `variable_collection` | `variable_collection_create()` | `variable_collection_destroy(coll)` |
| `type_def` | `type_def_create()` | `type_def_destroy(type, keep_members)` |
| `function_def` | `function_def_create()` | `function_def_destroy(func)` |
| `basic_block` | `basic_block_create()` | `basic_block_destroy(block)` |

Deep-copy functions are provided for expressions and variables:

| Function | Description |
|----------|-------------|
| `expression_def_copy(src, &dst)` | Recursively clones an expression tree |
| `variable_def_copy(src, dst)` | Copies all fields including initialization expressions |
| `variable_collection_copy(src, dst)` | Copies the variable and its slot number |

All destructors are recursive — destroying a `function_def` destroys its
parameters, all basic blocks, and every expression within them.

---

## Error Handling

AST operations that can fail return `ast_error_t`:

| Code | Name | Meaning |
|------|------|---------|
| 0 | `AST_SUCCESS` | Operation succeeded |
| -1 | `AST_ERROR_NULL_POINTER` | NULL argument passed |
| -2 | `AST_ERROR_ALLOCATION_FAILED` | `malloc` returned NULL |
| -3 | `AST_ERROR_INVALID_ARGUMENT` | Invalid parameter value |

Copy functions perform rollback cleanup on failure — partially-copied subtrees
are freed before returning the error code.
