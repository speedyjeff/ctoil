#include <stdio.h>

// emit_il:file validate
// run: exit 0
// run: stdout "basic=42 switch=3\n"
// run: stderr ""

int AddRuntimeValue(int a, int b) {
	return a + b;
}

int SelectRuntimeValue(int value) {
	switch (value) {
	case 1:
		return 10;
	case 2:
		return 3;
	default:
		return -1;
	}
}

int main() {
	int total = 0;
	for (int i = 0; i < 6; i++) {
		total = AddRuntimeValue(total, 7);
	}

	int selected = SelectRuntimeValue(2);
	printf("basic=%d switch=%d\n", total, selected);
	if (total != 42 || selected != 3) {
		return 1;
	}
	return 0;
}
