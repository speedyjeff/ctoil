#ifndef IL_ANALYZE_STACK_H
#define IL_ANALYZE_STACK_H

typedef struct IlInstructionEffectStruct {
	int stack_delta;
	int resets_stack;
	int branch_count;
	int call_count;
	int pal_call_count;
	int newobj_count;
	int box_count;
	int unbox_count;
} IlInstructionEffect;

void IlInstructionEffectInit(IlInstructionEffect* effect);
void IlEstimateInstructionEffect(const char* line, const char* opcode, int method_returns_value, IlInstructionEffect* effect);

#endif
