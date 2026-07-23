#pragma once

// Token ids are intentionally stable because diagnostics/tests compare token output.
typedef enum tokens_enum
{
    INVALID = 0,

    // variable name or user define type or function
    IDENTIFIER = 1,

    PRE_PROCESSOR = 2,

    NUMBER_CONSTANT = 3,
    STRING_CONSTANT = 4,
    CHAR_CONSTANT = 5,
    
    RIGHT_PARAM = 6,
    LEFT_PARAM = 7,
    RIGHT_CURLYBRACE = 8,
    LEFT_CURLYBRACE = 9,
    RIGHT_BRACKET = 10,
    LEFT_BRACKET = 11,

    ASTERISK = 12,

    SEMICOLON = 13,
    COMMA = 14,
    COLON = 15,

    ASSIGNMENT = 16,
    OPERATOR = 17,
    DEREFERENCE = 18,
    DOTREFERENCE = 19,

    KEYWORD_AUTO = 20,
    KEYWORD_BREAK = 21,
    KEYWORD_CASE = 22,
    KEYWORD_CHAR = 23,
    KEYWORD_CONST = 24,
    KEYWORD_CONTINUE = 25,
    KEYWORD_DEFAULT = 26,
    KEYWORD_DO = 27,
    KEYWORD_DOUBLE = 28,
    KEYWORD_ELSE = 29,
    KEYWORD_ENUM = 30,
    KEYWORD_EXTERN = 31,
    KEYWORD_FLOAT = 32,
    KEYWORD_FOR = 33,
    KEYWORD_GOTO = 34,
    KEYWORD_IF = 35,
    KEYWORD_INT = 36,
    KEYWORD_LONG = 37,
    KEYWORD_REGISTER = 38,
    KEYWORD_RETURN = 39,
    KEYWORD_SHORT = 40,
    KEYWORD_SIGNED = 41,
    KEYWORD_SIZEOF = 42,
    KEYWORD_STATIC = 43,
    KEYWORD_STRUCT = 44,
    KEYWORD_SWITCH = 45,
    KEYWORD_TYPEDEF = 46,
    KEYWORD_UNION = 47, 
    KEYWORD_UNSIGNED = 48,
    KEYWORD_VOID = 49,
    KEYWORD_VOLATILE = 50,
    KEYWORD_WHILE = 51,

    // Additional tokens
    ELLIPSIS = 52,

    START_OF_FILE = 1023,
    END_OF_FILE = 1024
} tokens;


