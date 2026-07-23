#include <stdlib.h>

// emit_il:file validate

// emit_il:pattern rem
// emit_il:pattern brfalse
// emit_il:pattern ldc.i4 0x1
int ControlFlowFunction(int a) {
	if (a % 2 == 0) return 1;
	return 0;
}

int NestedFunction() {
	int a = 0;
	if (a == 0 || a == 1) {
		if (a == 0) {
			return 0;
		}
		else {
			return 1;
		}
	}
	else {
		return 2;
	}
}

int IfExpressionFunction() {
	int a = 0;
	int b = 1;
	if (a == 1 && b == 0) {
		if (a + 1 == 2)
			if (b + a == 3)
				return 1;
	}
	else if (b % 2 == 1) {
		return 3;
	}
	else {
		return 2;
	}

	return 4;
}

// emit_il:pattern brtrue logical_true_
// emit_il:pattern brfalse
int IfExpressionFunction2() {
	int a = 0;
	int b = 1;
	if (a == 0 || b == 1 && 1 == (a + b)) return 1;
	else return 0;
}

int IfExpressionFunction3() {
	int a = 0;
	int b = 0;
	if ((a == b && a == 1) || a % 2 == 0) {
		return 1;
	}
	return 0;
}

// emit_il:pattern stloc c
// emit_il:pattern stloc a
int ComplexExpressionFunction() {
	int a = 0;
	int b = 1;
	int c = b += 1;
	if (a = (b + 1) == 1) {
		return 0;
	}
	return 1;
}

int InnerBlocksFunction1() {
	int a = 0;
	{
		int b = 1;
		a = b;
	}
	return 0;
}

// comments

/*
* multi-line comment
*/

/**
* multi-line comment
**/

int FinalControlFlow() {
	return 0;
}

// include that changes which function parameters are included
void ControlFlowFunction1(
#ifdef A
	int a
#elif B
	int b
#else
	int c
#endif
) {
	return 0;
}

// include that changes the function name
#ifdef A
void ControlFlowFunction2()
#else
void ControlFlowFunction2Ex()
#endif
{
	return 1;
}

// def in switch statement
void Function() {
	switch (1) {
#ifdef A
	case 1:
		return 1;
#else
	case 2:
		return 2;
#endif
	}
}

void DefaultSwitchFunction(int a) {
	switch (a) {
	case 1: return 1;
	case 2: return 2;
	case 3:
	default:
		return -1;
	}
}

// Goto and labels
// emit_il:pattern br start
int GotoBasicFunction() {
	int i = 0;
	start:
	i++;
	if (i < 10) goto start;
	return i;
}

int GotoForwardFunction() {
	int x = 0;
	if (x == 0) goto end;
	x = 10;
	end:
	return x;
}

void GotoErrorHandlingFunction(int error) {
	if (error) goto cleanup;
	int result = 42;
	cleanup:
	return;
}

int GotoNestedFunction() {
	int sum = 0;
	outer:
	for (int i = 0; i < 5; i++) {
		for (int j = 0; j < 5; j++) {
			sum++;
			if (sum == 10) goto outer;
		}
	}
	return sum;
}

// Do-while loops
// emit_il:pattern do_while_start_
// emit_il:pattern brfalse do_while_end_
int DoWhileBasicFunction() {
	int i = 0;
	do {
		i++;
	} while (i < 10);
	return i;
}

int DoWhileComplexCondition() {
	int x = 0, y = 10;
	do {
		x++;
		y--;
	} while (x < y && y > 0);
	return x + y;
}

int DoWhileWithBreak() {
	int count = 0;
	do {
		count++;
		if (count > 5) break;
	} while (count < 100);
	return count;
}

int DoWhileWithContinue() {
	int sum = 0;
	int i = 0;
	do {
		i++;
		if (i % 2 == 0) continue;
		sum += i;
	} while (i < 10);
	return sum;
}

int DoWhileSingleIteration() {
	int x = 100;
	do {
		x = 42;
	} while (0);
	return x;
}

// Empty and null statements
void EmptyStatementForLoop() {
	int i;
	for (i = 0; i < 10; i++)
		;
}

int EmptyStatementWhileLoop() {
	int i = 0;
	while (i++ < 10)
		;
	return i;
}

void NullStatementIf(int condition) {
	if (condition)
		;
	else
		return;
}

void EmptyBlock() {
	{
	}
}

// Switch fall-through patterns
// emit_il:pattern ldc.i4 0x7B
// emit_il:pattern ldc.i4 0x5
int FallThroughSwitch(int x) {
	int result = 0;
	switch(x) {
		case 1:
		case 2:
		case 3:
			result = 123;
			break;
		case 4:
			result += 4;
		case 5:
			result += 5;
			break;
		default:
			result = -1;
	}
	return result;
}

// emit_il:pattern ldc.i4 0x64
// emit_il:pattern ldc.i4 0xC8
int MultipleFallThrough(int x) {
	switch(x) {
		case 0:
		case 1:
		case 2:
		case 3:
		case 4:
			return 100;
		case 5:
		case 6:
			return 200;
		default:
			return -1;
	}
}

// emit_il:pattern ldc.i4 0x3
// emit_il:pattern ldc.i4 0x2
// emit_il:pattern ldc.i4 0x1
int FallThroughWithStatements(int x) {
	int sum = 0;
	switch(x) {
		case 3:
			sum += 3;
		case 2:
			sum += 2;
		case 1:
			sum += 1;
			break;
		default:
			sum = 0;
	}
	return sum;
}
