#ifndef IL_ANALYZE_MODEL_H
#define IL_ANALYZE_MODEL_H

#define IL_ANALYZE_MAX_METHODS 512
#define IL_ANALYZE_NAME_LENGTH 128
#define IL_ANALYZE_TYPE_LENGTH 64
#define IL_ANALYZE_PATH_LENGTH 512

typedef struct IlInstructionEffectStruct IlInstructionEffect;

typedef struct IlMethodStatsStruct {
	char name[IL_ANALYZE_NAME_LENGTH];
	char return_type[IL_ANALYZE_TYPE_LENGTH];
	int returns_value;
	int instruction_count;
	int branch_count;
	int call_count;
	int pal_call_count;
	int newobj_count;
	int box_count;
	int unbox_count;
	int fallback_count;
	int declared_maxstack;
	int estimated_stack;
	int estimated_max_stack;
} IlMethodStats;

typedef struct IlFileStatsStruct {
	char path[IL_ANALYZE_PATH_LENGTH];
	IlMethodStats methods[IL_ANALYZE_MAX_METHODS];
	int method_count;
	int instruction_count;
	int branch_count;
	int call_count;
	int pal_call_count;
	int newobj_count;
	int box_count;
	int unbox_count;
	int fallback_method_count;
	int peak_declared_maxstack;
	int peak_estimated_stack;
} IlFileStats;

void IlMethodStatsInit(IlMethodStats* stats, const char* name, const char* return_type);
void IlFileStatsInit(IlFileStats* stats, const char* path);
int IlFileStatsAddMethod(IlFileStats* stats, const char* name, const char* return_type);
void IlMethodStatsSetDeclaredMaxStack(IlFileStats* stats, int method_index, int maxstack);
void IlMethodStatsMarkFallback(IlFileStats* stats, int method_index);
void IlMethodStatsResetEstimatedStack(IlFileStats* stats, int method_index);
void IlMethodStatsApplyEffect(IlFileStats* stats, int method_index, const IlInstructionEffect* effect);
void IlFileStatsFinalize(IlFileStats* stats);
void IlFileStatsAccumulate(IlFileStats* total, const IlFileStats* item);

#endif
