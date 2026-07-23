#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// emit_il:file validate

// Tests for PAL annotation-driven string-dest rewriting.
// When a PAL function's first arg resolves to string (immutable), the emitter
// creates a temp char[] buffer, calls the PAL's char[] overload, then converts
// back to string.  Three modes: default (write-only), modify (prefill), format.

typedef struct NamedItem {
	char* name;
	int id;
} NamedItem;

typedef struct Container {
	NamedItem* item;
	char* label;
} Container;

// ---------- default mode: strcpy_s on simple string variable ----------
// The emitter creates a temp char[], calls strcpy_s(char[], ...), converts
// back to string via char_buffer_to_string and stores into the variable.
// emit_il:pattern newarr [mscorlib]System.Char
// emit_il:pattern call int32 PALIL::strcpy_s(char[], uint64, string)
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
// emit_il:pattern stloc dest
void StringDestDefaultVariable() {
	char* dest = "initial";
	const char* src = "replaced";
	strcpy_s(dest, 128, src);
}

// ---------- default mode: strcpy_s on member access destination ----------
// emit_il:pattern newarr [mscorlib]System.Char
// emit_il:pattern call int32 PALIL::strcpy_s(char[], uint64, string)
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
// emit_il:pattern stfld string class NamedItem::name
void StringDestDefaultMemberAccess() {
	NamedItem item;
	item.id = 1;
	const char* src = "new_name";
	strcpy_s(item.name, 128, src);
}

// ---------- modify mode: strcat_s on simple string variable ----------
// The emitter prefills the temp with current dest content before calling PAL.
// emit_il:pattern call int32 PALIL::copy_string_to_buffer(string, char[])
// emit_il:pattern call int32 PALIL::strcat_s(char[], uint64, string)
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
// emit_il:pattern stloc dest
void StringDestModifyVariable() {
	char* dest = "hello";
	const char* suffix = " world";
	strcat_s(dest, 128, suffix);
}

// ---------- modify mode: strcat_s on member access destination ----------
// emit_il:pattern call int32 PALIL::copy_string_to_buffer(string, char[])
// emit_il:pattern call int32 PALIL::strcat_s(char[], uint64, string)
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
// emit_il:pattern stfld string class NamedItem::name
void StringDestModifyMemberAccess() {
	NamedItem item;
	item.name = "prefix";
	strcat_s(item.name, 256, "_suffix");
}

// ---------- format mode: snprintf on simple string variable ----------
// The format handler uses format_printf + String.Format instead of temp char[].
// emit_il:pattern call string PALIL::format_printf(string)
// emit_il:pattern call string [mscorlib]System.String::Format(string, object)
// emit_il:pattern stloc dest
void StringDestFormatVariable() {
	char* dest = "";
	int value = 42;
	snprintf(dest, 128, "value=%d", value);
}

// ---------- format mode: sprintf_s on member access destination ----------
// emit_il:pattern call string PALIL::format_printf(string)
// emit_il:pattern call string [mscorlib]System.String::Format(string, object)
// emit_il:pattern stfld string class NamedItem::name
void StringDestFormatMemberAccess() {
	NamedItem item;
	item.id = 7;
	sprintf_s(item.name, 256, "item_%d", item.id);
}

// ---------- format mode: snprintf with multiple args ----------
// emit_il:pattern call string PALIL::format_printf(string)
// emit_il:pattern newarr [mscorlib]System.Object
// emit_il:pattern call string [mscorlib]System.String::Format(string, object[])
void StringDestFormatMultipleArgs() {
	char* dest = "";
	int a = 1;
	int b = 2;
	snprintf(dest, 256, "%d+%d=%d", a, b, a + b);
}

// ---------- char[] destination: normal PAL call (no rewriting) ----------
// When the destination is char[] (mutable), the PAL's char[] overload is
// called directly without the temp buffer roundtrip.
// emit_il:pattern newarr char
// emit_il:pattern call int32 PALIL::strcpy_s(char[], int32, string)
void CharArrayDestPassthrough() {
	char dest[128];
	strcpy_s(dest, 128, "direct");
}

// ---------- char[] destination: strcat_s normal PAL call ----------
// emit_il:pattern call int32 PALIL::strcpy_s(char[], int32, string)
// emit_il:pattern call int32 PALIL::strcat_s(char[], int32, string)
void CharArrayDestConcatPassthrough() {
	char dest[128];
	strcpy_s(dest, 128, "hello");
	strcat_s(dest, 128, " world");
}

// ---------- default mode: deep member access chain ----------
// emit_il:pattern newarr [mscorlib]System.Char
// emit_il:pattern call string PALIL::char_buffer_to_string(char[])
// emit_il:pattern stfld string class Container::label
void StringDestDeepMemberAccess() {
	Container c;
	c.label = "old";
	strcpy_s(c.label, 128, "new_label");
}

// ---------- format mode: format string with no extra args ----------
// emit_il:pattern call string PALIL::format_printf(string)
// emit_il:pattern stloc dest
void StringDestFormatNoArgs() {
	char* dest = "";
	snprintf(dest, 128, "no args here");
}
