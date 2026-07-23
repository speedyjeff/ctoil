#include "il_analyze_report.h"
#include <stdio.h>

static void IlPrintTopMethods(const IlFileStats* stats, int top_count) {
	int used[IL_ANALYZE_MAX_METHODS] = { 0 };
	int limit = top_count;
	int rank = 0;
	int has_named_methods = 0;

	if (stats == NULL || stats->method_count <= 0) {
		return;
	}

	rank = 0;
	for (; rank < stats->method_count; rank++) {
		if (stats->methods[rank].name[0] != '\0') {
			has_named_methods = 1;
			break;
		}
	}

	if (has_named_methods == 0) {
		return;
	}

	if (limit <= 0 || limit > stats->method_count) {
		limit = stats->method_count;
	}

	printf("  hottest methods:\n");
	rank = 0;
	for (; rank < limit; rank++) {
		int best_index = -1;
		int i = 0;

		i = 0;
		for (; i < stats->method_count; i++) {
			if (used[i] != 0) {
				continue;
			}
			if (stats->methods[i].name[0] == '\0') {
				continue;
			}
			if (best_index < 0) {
				best_index = i;
				continue;
			}
			if (stats->methods[i].instruction_count > stats->methods[best_index].instruction_count) {
				best_index = i;
			}
		}

		if (best_index < 0) {
			break;
		}

		used[best_index] = 1;
		printf("    %d. %s  instructions=%d  est_stack=%d  calls=%d  pal=%d  branches=%d",
			rank + 1,
			stats->methods[best_index].name,
			stats->methods[best_index].instruction_count,
			stats->methods[best_index].estimated_max_stack,
			stats->methods[best_index].call_count,
			stats->methods[best_index].pal_call_count,
			stats->methods[best_index].branch_count);
		if (stats->methods[best_index].fallback_count != 0) {
			printf("  fallback");
		}
		printf("\n");
	}
}

static void IlPrintMethodDetails(const IlFileStats* stats) {
	int i = 0;

	if (stats == NULL) {
		return;
	}

	printf("  methods:\n");
	i = 0;
	for (; i < stats->method_count; i++) {
		printf("    %-32s ret=%-8s instr=%-4d calls=%-3d pal=%-3d branches=%-3d maxstack=%-3d est=%-3d",
			stats->methods[i].name,
			stats->methods[i].return_type[0] != '\0' ? stats->methods[i].return_type : "unknown",
			stats->methods[i].instruction_count,
			stats->methods[i].call_count,
			stats->methods[i].pal_call_count,
			stats->methods[i].branch_count,
			stats->methods[i].declared_maxstack,
			stats->methods[i].estimated_max_stack);
		if (stats->methods[i].fallback_count != 0) {
			printf(" fallback");
		}
		printf("\n");
	}
}

void IlPrintFileReport(const IlFileStats* stats, int show_details, int top_count) {
	if (stats == NULL) {
		return;
	}

	printf("%s\n", stats->path);
	printf("  methods=%d  instructions=%d  calls=%d  pal=%d  branches=%d  newobj=%d  box=%d  unbox=%d  fallback=%d\n",
		stats->method_count,
		stats->instruction_count,
		stats->call_count,
		stats->pal_call_count,
		stats->branch_count,
		stats->newobj_count,
		stats->box_count,
		stats->unbox_count,
		stats->fallback_method_count);
	printf("  declared maxstack=%d  estimated max stack=%d\n",
		stats->peak_declared_maxstack,
		stats->peak_estimated_stack);

	if (show_details != 0) {
		IlPrintMethodDetails(stats);
	}
	else {
		IlPrintTopMethods(stats, top_count);
	}

	printf("\n");
}
