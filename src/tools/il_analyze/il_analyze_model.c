#include "il_analyze_model.h"
#include "il_analyze_stack.h"
#include <string.h>

void IlMethodStatsInit(IlMethodStats* stats, const char* name, const char* return_type) {
	if (stats == NULL) {
		return;
	}

	stats->name[0] = '\0';
	stats->return_type[0] = '\0';
	stats->returns_value = 0;
	stats->instruction_count = 0;
	stats->branch_count = 0;
	stats->call_count = 0;
	stats->pal_call_count = 0;
	stats->newobj_count = 0;
	stats->box_count = 0;
	stats->unbox_count = 0;
	stats->fallback_count = 0;
	stats->declared_maxstack = 0;
	stats->estimated_stack = 0;
	stats->estimated_max_stack = 0;

	if (name != NULL) {
		strcpy_s(stats->name, IL_ANALYZE_NAME_LENGTH, name);
	}
	if (return_type != NULL) {
		strcpy_s(stats->return_type, IL_ANALYZE_TYPE_LENGTH, return_type);
	}

	if (stats->return_type[0] != '\0' && strcmp(stats->return_type, "void") != 0) {
		stats->returns_value = 1;
	}
}

void IlFileStatsInit(IlFileStats* stats, const char* path) {
	if (stats == NULL) {
		return;
	}

	stats->path[0] = '\0';
	stats->method_count = 0;
	stats->instruction_count = 0;
	stats->branch_count = 0;
	stats->call_count = 0;
	stats->pal_call_count = 0;
	stats->newobj_count = 0;
	stats->box_count = 0;
	stats->unbox_count = 0;
	stats->fallback_method_count = 0;
	stats->peak_declared_maxstack = 0;
	stats->peak_estimated_stack = 0;

	if (path != NULL) {
		strcpy_s(stats->path, IL_ANALYZE_PATH_LENGTH, path);
	}
}

int IlFileStatsAddMethod(IlFileStats* stats, const char* name, const char* return_type) {
	int method_index = 0;
	IlMethodStats* method = NULL;

	if (stats == NULL || stats->method_count >= IL_ANALYZE_MAX_METHODS) {
		return -1;
	}

	method_index = stats->method_count;
	method = &stats->methods[method_index];
	IlMethodStatsInit(method, name, return_type);

	stats->method_count += 1;
	return method_index;
}

void IlMethodStatsSetDeclaredMaxStack(IlFileStats* stats, int method_index, int maxstack) {
	IlMethodStats* method = NULL;

	if (stats == NULL || method_index < 0 || method_index >= stats->method_count) {
		return;
	}

	method = &stats->methods[method_index];
	method->declared_maxstack = maxstack;
}

void IlMethodStatsMarkFallback(IlFileStats* stats, int method_index) {
	IlMethodStats* method = NULL;

	if (stats == NULL || method_index < 0 || method_index >= stats->method_count) {
		return;
	}

	method = &stats->methods[method_index];
	method->fallback_count = 1;
}

void IlMethodStatsResetEstimatedStack(IlFileStats* stats, int method_index) {
	IlMethodStats* method = NULL;

	if (stats == NULL || method_index < 0 || method_index >= stats->method_count) {
		return;
	}

	method = &stats->methods[method_index];
	method->estimated_stack = 0;
}

void IlMethodStatsApplyEffect(IlFileStats* stats, int method_index, const IlInstructionEffect* effect) {
	IlMethodStats* method = NULL;

	if (stats == NULL || effect == NULL || method_index < 0 || method_index >= stats->method_count) {
		return;
	}

	method = &stats->methods[method_index];
	method->instruction_count = method->instruction_count + 1;
	method->branch_count = method->branch_count + effect->branch_count;
	method->call_count = method->call_count + effect->call_count;
	method->pal_call_count = method->pal_call_count + effect->pal_call_count;
	method->newobj_count = method->newobj_count + effect->newobj_count;
	method->box_count = method->box_count + effect->box_count;
	method->unbox_count = method->unbox_count + effect->unbox_count;
	method->estimated_stack = method->estimated_stack + effect->stack_delta;

	if (method->estimated_stack < 0) {
		method->estimated_stack = 0;
	}
	if (method->estimated_stack > method->estimated_max_stack) {
		method->estimated_max_stack = method->estimated_stack;
	}
	if (effect->resets_stack != 0) {
		method->estimated_stack = 0;
	}
}

void IlFileStatsFinalize(IlFileStats* stats) {
	int i = 0;

	if (stats == NULL) {
		return;
	}

	stats->instruction_count = 0;
	stats->branch_count = 0;
	stats->call_count = 0;
	stats->pal_call_count = 0;
	stats->newobj_count = 0;
	stats->box_count = 0;
	stats->unbox_count = 0;
	stats->fallback_method_count = 0;
	stats->peak_declared_maxstack = 0;
	stats->peak_estimated_stack = 0;

	i = 0;
	for (; i < stats->method_count; i++) {
		stats->instruction_count += stats->methods[i].instruction_count;
		stats->branch_count += stats->methods[i].branch_count;
		stats->call_count += stats->methods[i].call_count;
		stats->pal_call_count += stats->methods[i].pal_call_count;
		stats->newobj_count += stats->methods[i].newobj_count;
		stats->box_count += stats->methods[i].box_count;
		stats->unbox_count += stats->methods[i].unbox_count;
		if (stats->methods[i].fallback_count != 0) {
			stats->fallback_method_count += 1;
		}
		if (stats->methods[i].declared_maxstack > stats->peak_declared_maxstack) {
			stats->peak_declared_maxstack = stats->methods[i].declared_maxstack;
		}
		if (stats->methods[i].estimated_max_stack > stats->peak_estimated_stack) {
			stats->peak_estimated_stack = stats->methods[i].estimated_max_stack;
		}
	}
}

void IlFileStatsAccumulate(IlFileStats* total, const IlFileStats* item) {
	if (total == NULL || item == NULL) {
		return;
	}

	total->method_count += item->method_count;
	total->instruction_count += item->instruction_count;
	total->branch_count += item->branch_count;
	total->call_count += item->call_count;
	total->pal_call_count += item->pal_call_count;
	total->newobj_count += item->newobj_count;
	total->box_count += item->box_count;
	total->unbox_count += item->unbox_count;
	total->fallback_method_count += item->fallback_method_count;

	if (item->peak_declared_maxstack > total->peak_declared_maxstack) {
		total->peak_declared_maxstack = item->peak_declared_maxstack;
	}
	if (item->peak_estimated_stack > total->peak_estimated_stack) {
		total->peak_estimated_stack = item->peak_estimated_stack;
	}
}
