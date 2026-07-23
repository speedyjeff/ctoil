#pragma once

#include <stdlib.h>

#include "tokenizer.h"
#include "list.h"
#include "ast.h"

// Public expression entry points.  Callers choose whether top-level comma is a
// list separator or part of the expression tree.

// C uses ',' in two different ways:
//   1) as a separator in outer lists such as function arguments, declarators, and
//      initializer elements
//   2) as the comma operator inside a single expression (for example `a++, b++, c`)
//
// Use read_expression() when the caller is already parsing a comma-separated list
// and needs the expression parser to stop at the next top-level comma.
//
// Use read_expression_allow_comma() when the caller expects one full expression
// slot, such as a return statement, condition, or expression statement, where a
// top-level comma should stay inside the expression tree.
expression_def* read_expression(tokenizer_token* token);
expression_def* read_expression_allow_comma(tokenizer_token* token);
list* read_expression_list(tokenizer_token* token);
