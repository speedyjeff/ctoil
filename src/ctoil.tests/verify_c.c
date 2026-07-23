#include "verify_c.h"
#include "..\ctoil\emit\c\emit_c.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

static int strings_are_equal(const char* left, const char* right) {
	if (left == NULL || right == NULL) {
		return left == right;
	}
	return strcmp(left, right) == 0;
}

static int variables_match_surface(variable_def* left, variable_def* right) {
	if (left == NULL || right == NULL) {
		return left == right;
	}

	if (left->kind != right->kind ||
		strings_are_equal(left->name, right->name) != 1) {
		return 0;
	}

	return 1;
}

static int functions_match_surface(function_def* left, function_def* right) {
	if (left == NULL || right == NULL) {
		return left == right;
	}

	if (left->kind != right->kind ||
		strings_are_equal(left->name, right->name) != 1 ||
		strings_are_equal(left->return_type, right->return_type) != 1) {
		return 0;
	}

	return 1;
}

static int list_contains_matching_variable(list* variables, variable_def* target) {
	if (variables == NULL || target == NULL) {
		return 0;
	}

	for (int i = 0; i < variables->length; ++i) {
		if (variables_match_surface(variables->values[i], target) == 1) {
			return 1;
		}
	}

	return 0;
}

static int list_contains_matching_function(list* functions, function_def* target) {
	if (functions == NULL || target == NULL) {
		return 0;
	}

	for (int i = 0; i < functions->length; ++i) {
		if (functions_match_surface(functions->values[i], target) == 1) {
			return 1;
		}
	}

	return 0;
}

static int contexts_match_surface(semanticizer_context* left, semanticizer_context* right) {
	if (left == NULL || right == NULL) {
		return left == right;
	}

	if (left->all_types == NULL || right->all_types == NULL ||
		left->all_variables == NULL || right->all_variables == NULL ||
		left->all_functions == NULL || right->all_functions == NULL) {
		return 0;
	}

	if (left->all_types->length != right->all_types->length ||
		left->all_variables->length != right->all_variables->length ||
		left->all_functions->length != right->all_functions->length) {
		printf("emit surface length mismatch: types %d/%d vars %d/%d funcs %d/%d\n",
			left->all_types->length, right->all_types->length,
			left->all_variables->length, right->all_variables->length,
			left->all_functions->length, right->all_functions->length);
		return 0;
	}

	for (int i = 0; i < left->all_variables->length; ++i) {
		if (list_contains_matching_variable(right->all_variables, left->all_variables->values[i]) != 1) {
			variable_def* variable = left->all_variables->values[i];
			printf("emit surface variable mismatch: %s\n",
				variable != NULL && variable->name != NULL ? variable->name : "(null)");
			return 0;
		}
	}

	for (int i = 0; i < left->all_functions->length; ++i) {
		if (list_contains_matching_function(right->all_functions, left->all_functions->values[i]) != 1) {
			function_def* function = left->all_functions->values[i];
			printf("emit surface function mismatch: %s\n",
				function != NULL && function->name != NULL ? function->name : "(null)");
			return 0;
		}
	}

	return 1;
}

static int verify_emit_roundtrip(const char* path, const char* emitted_path, semanticizer_context* context) {
	char roundtrip_path[MAX_PATH_LENGTH] = { 0 };
	FILE* fp = NULL;
	semanticizer_context* roundtrip_context = NULL;
	semanticizer_context* second_roundtrip_context = NULL;
	int ret = 0;

	if (path == NULL || emitted_path == NULL || context == NULL) {
		return 0;
	}

	if (create_test_output_path(path, "c", "roundtrip.c", roundtrip_path, sizeof(roundtrip_path)) != 1) {
		printf("  [emit-c] failed to prepare roundtrip output path\n");
		goto cleanup;
	}

	if (verify_all_tokens(emitted_path, 0) != 1) {
		printf("  [emit-c] failed to read emitted tokens for %s\n", path);
		goto cleanup;
	}

	roundtrip_context = verify_parse(emitted_path);
	if (roundtrip_context == NULL) {
		printf("  [emit-c] failed to parse emitted C for %s\n", path);
		goto cleanup;
	}

	if (contexts_match_surface(context, roundtrip_context) != 1) {
		printf("  [emit-c] emitted C changed the parsed surface for %s\n", path);
		goto cleanup;
	}

	if (fopen_s(&fp, roundtrip_path, "wb") != 0 || fp == NULL) {
		printf("  [emit-c] failed to open the roundtrip C file\n");
		goto cleanup;
	}
	if (emit_source_c_to_file(roundtrip_context, fp) != 1) {
		printf("  [emit-c] failed to re-emit C for validation\n");
		goto cleanup;
	}
	fclose(fp);
	fp = NULL;

	if (verify_all_tokens(roundtrip_path, 0) != 1) {
		printf("  [emit-c] failed to read round-tripped emitted tokens for %s\n", path);
		goto cleanup;
	}

	second_roundtrip_context = verify_parse(roundtrip_path);
	if (second_roundtrip_context == NULL) {
		printf("  [emit-c] failed to parse round-tripped emitted C for %s\n", path);
		goto cleanup;
	}

	if (contexts_match_surface(roundtrip_context, second_roundtrip_context) != 1) {
		printf("  [emit-c] round-tripped emitted C changed the parsed surface for %s\n", path);
		goto cleanup;
	}

	ret = 1;

cleanup:
	if (fp != NULL) fclose(fp);
	if (roundtrip_context != NULL) semanticizer_destroy(roundtrip_context);
	if (second_roundtrip_context != NULL) semanticizer_destroy(second_roundtrip_context);
	if (ret == 1 && roundtrip_path[0] != '\0') DeleteFileA(roundtrip_path);
	else if (ret != 1 && roundtrip_path[0] != '\0') {
		char display_path[MAX_PATH_LENGTH] = { 0 };
		format_display_path(roundtrip_path, display_path, sizeof(display_path));
		printf("  [emit-c] kept roundtrip C for inspection: %s\n", display_path);
	}
	return ret;
}

int verify_c_output(const char* path, semanticizer_context* context) {
	char emitted_path[MAX_PATH_LENGTH] = { 0 };
	char emit_log_path[MAX_PATH_LENGTH] = { 0 };
	char display_path[MAX_PATH_LENGTH] = { 0 };
	FILE* fp = NULL;
	int ret = 0;
	int saved_stderr = -1;

	if (create_test_output_path(path, "c", "emitted.c", emitted_path, sizeof(emitted_path)) != 1) {
		printf("  [emit-c] failed to prepare the output path\n");
		return 0;
	}
	if (create_test_output_path(path, "c", "emit.log", emit_log_path, sizeof(emit_log_path)) != 1) {
		printf("  [emit-c] failed to prepare the emit log path\n");
		return 0;
	}

	if (fopen_s(&fp, emitted_path, "wb") != 0 || fp == NULL) {
		printf("  [emit-c] failed to open the output file\n");
		return 0;
	}
	if (redirect_stderr_to_path(emit_log_path, &saved_stderr) != 1) {
		fclose(fp);
		printf("  [emit-c] failed to redirect diagnostics\n");
		return 0;
	}
	if (emit_source_c_to_file(context, fp) != 1) {
		restore_stderr(saved_stderr);
		printf("  [emit-c] failed to emit C\n");
		fclose(fp);
		return 0;
	}
	restore_stderr(saved_stderr);
	fclose(fp);
	DeleteFileA(emit_log_path);

	format_display_path(emitted_path, display_path, sizeof(display_path));
	printf("  [emit-c] %s\n", display_path);

	ret = verify_emit_roundtrip(path, emitted_path, context);
	if (ret != 1) {
		return 0;
	}

	return 1;
}
