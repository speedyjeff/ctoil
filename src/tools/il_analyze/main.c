#include "il_analyze_model.h"
#include "il_analyze_parser.h"
#include "il_analyze_report.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void IlPrintUsage(const char* exe_name) {
	printf("usage: %s [--details] [--top N] <file.il> [more.il...]\n", exe_name);
	printf("  --details  print every discovered method instead of only the hottest ones\n");
	printf("  --top N    show the top N methods by instruction count (default: 10)\n");
}

int main(int argc, char* argv[]) {
	IlFileStats totals;
	int show_details = 0;
	int top_count = 10;
	int input_count = 0;
	int analyzed_count = 0;
	int i = 0;

	IlFileStatsInit(&totals, "<totals>");

	if (argc <= 1) {
		IlPrintUsage(argv[0]);
		return 1;
	}

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--details") == 0) {
			show_details = 1;
			continue;
		}
		if (strcmp(argv[i], "--top") == 0) {
			if (i + 1 >= argc) {
				printf("missing value after --top\n");
				return 1;
			}
			top_count = atoi(argv[i + 1]);
			if (top_count <= 0) {
				top_count = 10;
			}
			i++;
			continue;
		}
		if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
			IlPrintUsage(argv[0]);
			return 0;
		}

		{
			IlFileStats file_stats;
			input_count++;
			if (IlAnalyzeFile(argv[i], &file_stats) != 1) {
				return 1;
			}

			IlPrintFileReport(&file_stats, show_details, top_count);
			IlFileStatsAccumulate(&totals, &file_stats);
			analyzed_count++;

			if (i + 1 < argc) {
				printf("\n");
			}
		}
	}

	if (input_count == 0 || analyzed_count == 0) {
		IlPrintUsage(argv[0]);
		return 1;
	}

	if (analyzed_count > 1) {
		printf("\ncombined totals\n");
		IlPrintFileReport(&totals, 0, top_count);
	}

	return 0;
}
