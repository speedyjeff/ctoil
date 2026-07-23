#include "il_analyze_stack.h"
#include "il_analyze_scan.h"
#include <string.h>

void IlInstructionEffectInit(IlInstructionEffect* effect) {
	if (effect == NULL) {
		return;
	}

	effect->stack_delta = 0;
	effect->resets_stack = 0;
	effect->branch_count = 0;
	effect->call_count = 0;
	effect->pal_call_count = 0;
	effect->newobj_count = 0;
	effect->box_count = 0;
	effect->unbox_count = 0;
}

static int IlCountSignatureParameters(const char* line) {
	const char* open_paren = NULL;
	const char* close_paren = NULL;
	int count = 0;
	int seen_token = 0;
	const char* cursor = NULL;

	if (line == NULL) {
		return 0;
	}

	open_paren = strchr(line, '(');
	close_paren = strrchr(line, ')');
	if (open_paren == NULL || close_paren == NULL || close_paren <= open_paren + 1) {
		return 0;
	}

	cursor = open_paren + 1;
	while (cursor < close_paren) {
		if (*cursor == ',') {
			count++;
			seen_token = 0;
		}
		else if (*cursor != ' ' && *cursor != '\t') {
			seen_token = 1;
		}
		cursor++;
	}

	if (seen_token != 0) {
		count++;
	}

	return count;
}

void IlEstimateInstructionEffect(const char* line, const char* opcode, int method_returns_value, IlInstructionEffect* effect) {
	int parameter_count = 0;

	if (opcode == NULL || effect == NULL) {
		return;
	}

	IlInstructionEffectInit(effect);

	if (strcmp(opcode, "nop") == 0) {
		return;
	}

	if (IlStartsWith(opcode, "ldc.") ||
		IlStartsWith(opcode, "ldstr") ||
		IlStartsWith(opcode, "ldnull") ||
		IlStartsWith(opcode, "ldloc") ||
		IlStartsWith(opcode, "ldarg") ||
		IlStartsWith(opcode, "ldftn")) {
		effect->stack_delta = 1;
		return;
	}

	if (IlStartsWith(opcode, "ldsfld")) {
		effect->stack_delta = 1;
		return;
	}

	if (IlStartsWith(opcode, "ldfld") ||
		IlStartsWith(opcode, "ldflda") ||
		IlStartsWith(opcode, "ldind.") ||
		IlStartsWith(opcode, "ldlen") ||
		IlStartsWith(opcode, "ldelema")) {
		effect->stack_delta = 0;
		return;
	}

	if (IlStartsWith(opcode, "ldelem")) {
		effect->stack_delta = -1;
		return;
	}

	if (strcmp(opcode, "dup") == 0) {
		effect->stack_delta = 1;
		return;
	}

	if (strcmp(opcode, "pop") == 0) {
		effect->stack_delta = -1;
		return;
	}

	if (IlStartsWith(opcode, "stloc") ||
		IlStartsWith(opcode, "starg")) {
		effect->stack_delta = -1;
		return;
	}

	if (IlStartsWith(opcode, "stfld") ||
		IlStartsWith(opcode, "stind.")) {
		effect->stack_delta = -2;
		return;
	}

	if (IlStartsWith(opcode, "stsfld")) {
		effect->stack_delta = -1;
		return;
	}

	if (IlStartsWith(opcode, "stelem")) {
		effect->stack_delta = -3;
		return;
	}

	if (strcmp(opcode, "box") == 0) {
		effect->box_count = 1;
		return;
	}

	if (IlStartsWith(opcode, "unbox")) {
		effect->unbox_count = 1;
		return;
	}

	if (strcmp(opcode, "newarr") == 0) {
		return;
	}

	if (strcmp(opcode, "newobj") == 0) {
		parameter_count = IlCountSignatureParameters(line);
		effect->stack_delta = 1 - parameter_count;
		effect->newobj_count = 1;
		return;
	}

	if (strcmp(opcode, "call") == 0 || strcmp(opcode, "callvirt") == 0) {
		parameter_count = IlCountSignatureParameters(line);
		effect->stack_delta = 0;
		if (strstr(line, " void ") == NULL) {
			effect->stack_delta = 1;
		}
		effect->stack_delta -= parameter_count;
		if (strstr(line, " instance ") != NULL) {
			effect->stack_delta -= 1;
		}
		effect->call_count = 1;
		if (strstr(line, "PALIL::") != NULL) {
			effect->pal_call_count = 1;
		}
		return;
	}

	if (IlStartsWith(opcode, "brfalse") ||
		IlStartsWith(opcode, "brtrue")) {
		effect->stack_delta = -1;
		effect->branch_count = 1;
		return;
	}

	if (IlStartsWith(opcode, "beq") ||
		IlStartsWith(opcode, "bne") ||
		IlStartsWith(opcode, "bge") ||
		IlStartsWith(opcode, "bgt") ||
		IlStartsWith(opcode, "ble") ||
		IlStartsWith(opcode, "blt")) {
		effect->stack_delta = -2;
		effect->branch_count = 1;
		return;
	}

	if (IlStartsWith(opcode, "br") ||
		IlStartsWith(opcode, "leave") ||
		strcmp(opcode, "switch") == 0) {
		effect->branch_count = 1;
		if (strcmp(opcode, "switch") == 0) {
			effect->stack_delta = -1;
		}
		return;
	}

	if (strcmp(opcode, "add") == 0 ||
		strcmp(opcode, "sub") == 0 ||
		strcmp(opcode, "mul") == 0 ||
		strcmp(opcode, "div") == 0 ||
		strcmp(opcode, "rem") == 0 ||
		strcmp(opcode, "and") == 0 ||
		strcmp(opcode, "or") == 0 ||
		strcmp(opcode, "xor") == 0 ||
		strcmp(opcode, "ceq") == 0 ||
		strcmp(opcode, "cgt") == 0 ||
		strcmp(opcode, "clt") == 0 ||
		strcmp(opcode, "shl") == 0 ||
		strcmp(opcode, "shr") == 0) {
		effect->stack_delta = -1;
		return;
	}

	if (strcmp(opcode, "neg") == 0 ||
		strcmp(opcode, "not") == 0 ||
		IlStartsWith(opcode, "conv.") ||
		strcmp(opcode, "castclass") == 0) {
		return;
	}

	if (strcmp(opcode, "throw") == 0) {
		effect->stack_delta = -1;
		effect->resets_stack = 1;
		return;
	}

	if (strcmp(opcode, "ret") == 0) {
		if (method_returns_value != 0) {
			effect->stack_delta = -1;
		}
		effect->resets_stack = 1;
		return;
	}
}
