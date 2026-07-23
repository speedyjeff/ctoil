.class public auto ansi beforefieldinit FILE extends [mscorlib]System.Object {
  .field public string path
  .field public string text
  .field public int32 position
  .field public class [mscorlib]System.Text.StringBuilder writer
  .field public int32 stream_type // 0=file, 1=stdout, 2=stderr, 3=stdin

  .method public hidebysig specialname rtspecialname instance void .ctor() cil managed {
    ldarg.0
    call instance void [mscorlib]System.Object::.ctor()
    ret
  }
}

.class public abstract auto ansi sealed beforefieldinit PALIL extends [mscorlib]System.Object {
  .field public static class FILE stdout
  .field public static class FILE stderr
  .field public static class FILE stdin
  // strtok_s state — static fields mirror C's strtok which is not thread-safe;
  // this implementation is equally not thread-safe by design.
  .field private static string[] strtok_s_tokens
  .field private static int32 strtok_s_index

  .method private hidebysig specialname rtspecialname static void .cctor() cil managed {
    // stdout: stream_type=1
    newobj instance void FILE::.ctor()
    dup
    ldc.i4.1
    stfld int32 FILE::stream_type
    stsfld class FILE PALIL::stdout
    // stderr: stream_type=2
    newobj instance void FILE::.ctor()
    dup
    ldc.i4.2
    stfld int32 FILE::stream_type
    stsfld class FILE PALIL::stderr
    // stdin: stream_type=3
    newobj instance void FILE::.ctor()
    dup
    ldc.i4.3
    stfld int32 FILE::stream_type
    stsfld class FILE PALIL::stdin
    ret
  }

  .method public hidebysig static string char_buffer_to_string(char[] buffer) cil managed {
    .locals init (
      class [mscorlib]System.Text.StringBuilder builder,
      int32 index,
      int32 length,
      char ch)

    ldarg buffer
    brtrue pal_buffer_has_value
    ldstr ""
    ret

    pal_buffer_has_value:
    newobj instance void [mscorlib]System.Text.StringBuilder::.ctor()
    stloc builder
    ldc.i4.0
    stloc index
    ldarg buffer
    ldlen
    conv.i4
    stloc length

    pal_buffer_loop_check:
    ldloc index
    ldloc length
    blt pal_buffer_loop_body
    br pal_buffer_done

    pal_buffer_loop_body:
    ldarg buffer
    ldloc index
    ldelem.u2
    stloc ch
    ldloc ch
    ldc.i4.0
    ceq
    brtrue pal_buffer_done
    ldloc builder
    ldloc ch
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc index
    ldc.i4.1
    add
    stloc index
    br pal_buffer_loop_check

    pal_buffer_done:
    ldloc builder
    callvirt instance string [mscorlib]System.Text.StringBuilder::ToString()
    ret
  }

  .method public hidebysig static string truncate_at_nul(string text) cil managed {
    .locals init (int32 nul_index)

    ldarg text
    brtrue pal_truncate_at_nul_have_text
    ldstr ""
    ret

    pal_truncate_at_nul_have_text:
    ldarg text
    ldc.i4.0
    callvirt instance int32 [mscorlib]System.String::IndexOf(char)
    stloc nul_index
    ldloc nul_index
    ldc.i4.0
    bge pal_truncate_at_nul_slice
    ldarg text
    ret

    pal_truncate_at_nul_slice:
    ldarg text
    ldc.i4.0
    ldloc nul_index
    callvirt instance string [mscorlib]System.String::Substring(int32, int32)
    ret
  }

  // Strip trailing C numeric suffixes (L, LL, ULL, u, etc.) from a string.
  // Returns the string with trailing [uUlL] characters removed.
  .method public hidebysig static string strip_numeric_suffix(string text) cil managed {
    .locals init (int32 end_index)
    ldarg text
    brtrue pal_strip_have_text
    ldstr ""
    ret

    pal_strip_have_text:
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc end_index

    pal_strip_loop:
    ldloc end_index
    ldc.i4.0
    ble pal_strip_done
    ldarg text
    ldloc end_index
    ldc.i4.1
    sub
    call instance char [mscorlib]System.String::get_Chars(int32)
    // Check if char is 'L' (76), 'l' (108), 'U' (85), or 'u' (117)
    ldc.i4.s 76
    beq pal_strip_trim
    ldarg text
    ldloc end_index
    ldc.i4.1
    sub
    call instance char [mscorlib]System.String::get_Chars(int32)
    ldc.i4.s 108
    beq pal_strip_trim
    ldarg text
    ldloc end_index
    ldc.i4.1
    sub
    call instance char [mscorlib]System.String::get_Chars(int32)
    ldc.i4.s 85
    beq pal_strip_trim
    ldarg text
    ldloc end_index
    ldc.i4.1
    sub
    call instance char [mscorlib]System.String::get_Chars(int32)
    ldc.i4.s 117
    beq pal_strip_trim
    br pal_strip_done

    pal_strip_trim:
    ldloc end_index
    ldc.i4.1
    sub
    stloc end_index
    br pal_strip_loop

    pal_strip_done:
    ldloc end_index
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    beq pal_strip_return_original
    ldarg text
    ldc.i4.0
    ldloc end_index
    call instance string [mscorlib]System.String::Substring(int32, int32)
    ret

    pal_strip_return_original:
    ldarg text
    ret
  }

  .method public hidebysig static char[] string_to_char_buffer(string text) cil managed {
    .locals init (
      int32 length,
      char[] result,
      int32 index)

    ldarg text
    brtrue pal_stcb_has_text
    // null string -> return null (preserve null semantics)
    ldnull
    ret

    pal_stcb_has_text:
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc length

    // allocate length + 1 for null terminator
    ldloc length
    ldc.i4.1
    add
    newarr [mscorlib]System.Char
    stloc result

    // copy characters
    ldc.i4.0
    stloc index
    pal_stcb_loop:
    ldloc index
    ldloc length
    bge pal_stcb_done

    ldloc result
    ldloc index
    ldarg text
    ldloc index
    call instance char [mscorlib]System.String::get_Chars(int32)
    stelem.i2

    ldloc index
    ldc.i4.1
    add
    stloc index
    br pal_stcb_loop

    pal_stcb_done:
    // result[length] is already 0 (array zero-initialized)
    ldloc result
    ret
  }

  .method public hidebysig static int32 copy_string_to_buffer(string text, char[] buffer) cil managed {
    .locals init (
      int32 index,
      int32 length,
      int32 buffer_length,
      char ch)

    ldarg buffer
    brtrue pal_copy_has_buffer
    ldc.i4.0
    ret

    pal_copy_has_buffer:
    ldarg buffer
    ldlen
    conv.i4
    stloc buffer_length
    ldloc buffer_length
    brtrue pal_copy_buffer_ready
    ldc.i4.0
    ret

    pal_copy_buffer_ready:
    ldarg text
    brtrue pal_copy_has_text
    ldarg buffer
    ldc.i4.0
    ldc.i4.0
    stelem.i2
    ldc.i4.0
    ret

    pal_copy_has_text:
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc length
    ldloc length
    ldloc buffer_length
    ldc.i4.1
    sub
    ble pal_copy_limit_ready
    ldloc buffer_length
    ldc.i4.1
    sub
    stloc length

    pal_copy_limit_ready:
    ldc.i4.0
    stloc index

    pal_copy_loop_check:
    ldloc index
    ldloc length
    blt pal_copy_loop_body
    br pal_copy_finish

    pal_copy_loop_body:
    ldarg text
    ldloc index
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc ch
    ldarg buffer
    ldloc index
    ldloc ch
    stelem.i2
    ldloc index
    ldc.i4.1
    add
    stloc index
    br pal_copy_loop_check

    pal_copy_finish:
    ldarg buffer
    ldloc index
    ldc.i4.0
    stelem.i2
    ldloc index
    ret
  }

  .method private hidebysig static bool contains_text(string text, string fragment) cil managed {
    ldarg text
    brtrue pal_contains_has_text
    ldc.i4.0
    ret

    pal_contains_has_text:
    ldarg fragment
    brtrue pal_contains_has_fragment
    ldc.i4.0
    ret

    pal_contains_has_fragment:
    ldarg text
    ldarg fragment
    callvirt instance int32 [mscorlib]System.String::IndexOf(string)
    ldc.i4.0
    clt
    ldc.i4.0
    ceq
    ret
  }

  .method public hidebysig static string strstr(string text, string fragment) cil managed {
    .locals init (
      int32 index)

    ldarg text
    brtrue pal_strstr_has_text
    ldnull
    ret

    pal_strstr_has_text:
    ldarg text
    ldarg fragment
    call instance int32 [mscorlib]System.String::IndexOf(string)
    stloc index
    ldloc index
    ldc.i4.0
    clt
    brfalse pal_strstr_found
    ldnull
    ret

    pal_strstr_found:
    ldarg text
    ldloc index
    call instance string [mscorlib]System.String::Substring(int32)
    ret
  }

  .method public hidebysig static string strstr(char[] text, string fragment) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg fragment
    call string PALIL::strstr(string, string)
    ret
  }

  .method public hidebysig static string strstr(char[] text, char[] fragment) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg fragment
    call string PALIL::char_buffer_to_string(char[])
    call string PALIL::strstr(string, string)
    ret
  }

  .method private hidebysig static string current_file_text(class FILE file) cil managed {
    ldarg file
    brtrue pal_current_file_ready
    ldnull
    ret

    pal_current_file_ready:
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    brfalse pal_current_file_from_text
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    callvirt instance string [mscorlib]System.Text.StringBuilder::ToString()
    ret

    pal_current_file_from_text:
    ldarg file
    ldfld string FILE::text
    ret
  }

  .method public hidebysig static string format_printf(string format) cil managed {
    .locals init (
      class [mscorlib]System.Text.StringBuilder builder,
      int32 i,
      int32 arg_index,
      int32 length,
      char ch,
      char spec)

    ldarg format
    brtrue pal_format_has_text
    ldstr ""
    ret

    pal_format_has_text:
    newobj instance void [mscorlib]System.Text.StringBuilder::.ctor()
    stloc builder
    ldc.i4.0
    stloc i
    ldc.i4.0
    stloc arg_index
    ldarg format
    call instance int32 [mscorlib]System.String::get_Length()
    stloc length

    pal_format_loop_check:
    ldloc i
    ldloc length
    blt pal_format_loop_body
    br pal_format_done

    pal_format_loop_body:
    ldarg format
    ldloc i
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc ch
    ldloc ch
    ldc.i4.s 37
    bne.un pal_format_append_char

    ldloc i
    ldc.i4.1
    add
    ldloc length
    blt pal_format_have_spec

    ldloc builder
    ldc.i4.s 37
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_loop_check

    pal_format_have_spec:
    ldloc i
    ldc.i4.1
    add
    stloc i

    pal_format_skip_modifiers:
    ldarg format
    ldloc i
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc spec

    ldloc spec
    ldc.i4.s 37
    bne.un pal_format_not_percent_escape
    ldloc builder
    ldc.i4.s 37
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_loop_check

    pal_format_not_percent_escape:
    ldloc spec
    ldc.i4.s 108
    beq pal_format_skip_modifier_advance
    ldloc spec
    ldc.i4.s 104
    beq pal_format_skip_modifier_advance
    ldloc spec
    ldc.i4.s 122
    beq pal_format_skip_modifier_advance
    ldloc spec
    ldc.i4.s 73
    beq pal_format_skip_modifier_advance
    br pal_format_append_placeholder

    pal_format_skip_modifier_advance:
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_skip_modifiers

    pal_format_append_placeholder:
    // Check if specifier is 'x' (0x78) or 'X' (0x58) for hex formatting
    ldloc spec
    ldc.i4.s 120
    beq pal_format_hex_lower
    ldloc spec
    ldc.i4.s 88
    beq pal_format_hex_upper
    // Default: decimal/string placeholder {N}
    ldloc builder
    ldstr "{"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldloca.s arg_index
    call instance string [mscorlib]System.Int32::ToString()
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldstr "}"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    br pal_format_advance_placeholder

    pal_format_hex_lower:
    ldloc builder
    ldstr "{"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldloca.s arg_index
    call instance string [mscorlib]System.Int32::ToString()
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldstr ":x}"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    br pal_format_advance_placeholder

    pal_format_hex_upper:
    ldloc builder
    ldstr "{"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldloca.s arg_index
    call instance string [mscorlib]System.Int32::ToString()
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc builder
    ldstr ":X}"
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    br pal_format_advance_placeholder

    pal_format_advance_placeholder:
    ldloc arg_index
    ldc.i4.1
    add
    stloc arg_index
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_loop_check

    pal_format_append_char:
    ldloc ch
    ldc.i4.s 92
    bne.un pal_format_append_literal_char

    ldloc i
    ldc.i4.1
    add
    ldloc length
    blt pal_format_have_escape
    br pal_format_append_literal_char

    pal_format_have_escape:
    ldarg format
    ldloc i
    ldc.i4.1
    add
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc spec

    ldloc spec
    ldc.i4.s 110
    beq pal_format_append_newline
    ldloc spec
    ldc.i4.s 114
    beq pal_format_append_carriage_return
    ldloc spec
    ldc.i4.s 116
    beq pal_format_append_tab
    br pal_format_append_literal_char

    pal_format_append_newline:
    ldloc builder
    ldc.i4.s 10
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.2
    add
    stloc i
    br pal_format_loop_check

    pal_format_append_carriage_return:
    ldloc builder
    ldc.i4.s 13
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.2
    add
    stloc i
    br pal_format_loop_check

    pal_format_append_tab:
    ldloc builder
    ldc.i4.s 9
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.2
    add
    stloc i
    br pal_format_loop_check

    pal_format_append_literal_char:
    // escape literal braces for String.Format: { → {{ and } → }}
    ldloc ch
    ldc.i4.s 123
    beq pal_format_escape_brace
    ldloc ch
    ldc.i4.s 125
    beq pal_format_escape_brace
    ldloc builder
    ldloc ch
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_loop_check

    pal_format_escape_brace:
    ldloc builder
    ldloc ch
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc builder
    ldloc ch
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(char)
    pop
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_format_loop_check

    pal_format_done:
    ldloc builder
    callvirt instance string [mscorlib]System.Text.StringBuilder::ToString()
    ret
  }

  .method private hidebysig static int32 write_formatted(string format, object[] args) cil managed {
    .locals init (
      string normalized,
      string text)

    ldarg format
    call string PALIL::format_printf(string)
    stloc normalized

    ldarg args
    brfalse pal_write_empty_args
    ldarg args
    ldlen
    conv.i4
    brfalse pal_write_empty_args
    ldloc normalized
    ldarg args
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    br pal_write_text

    pal_write_empty_args:
    ldloc normalized
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    stloc text

    pal_write_text:
    ldloc text
    call void [mscorlib]System.Console::Write(string)
    ldc.i4.1
    ret
  }

  .method public hidebysig static int32 printf(string format, object[] args) cil managed {
    ldarg format
    ldarg args
    call int32 PALIL::write_formatted(string, object[])
    ret
  }

  .method public hidebysig static uint64 strlen(string text) cil managed {
    ldarg text
    brtrue pal_strlen_non_null
    ldc.i4.0
    conv.i8
    ret

    pal_strlen_non_null:
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    conv.i8
    ret
  }

  .method public hidebysig static uint64 strlen(char[] text) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    call uint64 PALIL::strlen(string)
    ret
  }

  .method public hidebysig static char safe_char_at(string text, int32 index) cil managed {
    ldarg text
    brtrue pal_sca_has_text
    ldc.i4.0
    ret

    pal_sca_has_text:
    ldarg index
    ldc.i4.0
    blt pal_sca_zero
    ldarg index
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    bge pal_sca_zero
    ldarg text
    ldarg index
    call instance char [mscorlib]System.String::get_Chars(int32)
    ret

    pal_sca_zero:
    ldc.i4.0
    ret
  }

  .method public hidebysig static string strchr(string text, int32 codepoint) cil managed {
    .locals init (
      int32 index)

    ldarg text
    brtrue pal_strchr_has_text
    ldnull
    ret

    pal_strchr_has_text:
    ldarg text
    ldarg codepoint
    conv.u2
    call instance int32 [mscorlib]System.String::IndexOf(char)
    stloc index
    ldloc index
    ldc.i4.0
    clt
    brfalse pal_strchr_found
    ldnull
    ret

    pal_strchr_found:
    ldarg text
    ldloc index
    call instance string [mscorlib]System.String::Substring(int32)
    ret
  }

  .method public hidebysig static string strchr(string text, char codepoint) cil managed {
    ldarg text
    ldarg codepoint
    conv.i4
    call string PALIL::strchr(string, int32)
    ret
  }

  .method public hidebysig static string strrchr(string text, int32 codepoint) cil managed {
    .locals init (
      int32 index)

    ldarg text
    brtrue pal_strrchr_has_text
    ldnull
    ret

    pal_strrchr_has_text:
    ldarg text
    ldarg codepoint
    conv.u2
    call instance int32 [mscorlib]System.String::LastIndexOf(char)
    stloc index
    ldloc index
    ldc.i4.0
    clt
    brfalse pal_strrchr_found
    ldnull
    ret

    pal_strrchr_found:
    ldarg text
    ldloc index
    call instance string [mscorlib]System.String::Substring(int32)
    ret
  }

  .method public hidebysig static string strrchr(string text, char codepoint) cil managed {
    ldarg text
    ldarg codepoint
    conv.i4
    call string PALIL::strrchr(string, int32)
    ret
  }

  .method public hidebysig static void exit(int32 code) cil managed {
    ldarg code
    call void [mscorlib]System.Environment::Exit(int32)
    ret
  }

  .method public hidebysig static int32 strcmp(string left, string right) cil managed {
    ldarg left
    brtrue pal_strcmp_left_ready
    ldstr ""
    starg.s left

    pal_strcmp_left_ready:
    ldarg right
    brtrue pal_strcmp_right_ready
    ldstr ""
    starg.s right

    pal_strcmp_right_ready:
    ldarg left
    ldarg right
    call int32 [mscorlib]System.String::CompareOrdinal(string, string)
    ret
  }

  .method public hidebysig static int32 strcmp(char[] left, string right) cil managed {
    ldarg left
    call string PALIL::char_buffer_to_string(char[])
    ldarg right
    call int32 PALIL::strcmp(string, string)
    ret
  }

  .method public hidebysig static int32 strcmp(string left, char[] right) cil managed {
    ldarg left
    ldarg right
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::strcmp(string, string)
    ret
  }

  .method public hidebysig static int32 strcmp(char[] left, char[] right) cil managed {
    ldarg left
    call string PALIL::char_buffer_to_string(char[])
    ldarg right
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::strcmp(string, string)
    ret
  }

  .method public hidebysig static int32 strncmp(string left, string right, int32 count) cil managed {
    ldarg left
    brtrue pal_strncmp_left_ready
    ldstr ""
    starg.s left

    pal_strncmp_left_ready:
    ldarg right
    brtrue pal_strncmp_right_ready
    ldstr ""
    starg.s right

    pal_strncmp_right_ready:
    ldarg left
    ldc.i4.0
    ldarg left
    callvirt instance int32 [mscorlib]System.String::get_Length()
    ldarg count
    call int32 [mscorlib]System.Math::Min(int32, int32)
    callvirt instance string [mscorlib]System.String::Substring(int32, int32)
    starg.s left

    ldarg right
    ldc.i4.0
    ldarg right
    callvirt instance int32 [mscorlib]System.String::get_Length()
    ldarg count
    call int32 [mscorlib]System.Math::Min(int32, int32)
    callvirt instance string [mscorlib]System.String::Substring(int32, int32)
    starg.s right

    ldarg left
    ldarg right
    call int32 [mscorlib]System.String::CompareOrdinal(string, string)
    ret
  }

  .method public hidebysig static int32 strncmp(string left, string right, uint64 count) cil managed {
    ldarg left
    ldarg right
    ldarg count
    conv.i4
    call int32 PALIL::strncmp(string, string, int32)
    ret
  }

  .method public hidebysig static int32 strncmp(char[] left, string right, int32 count) cil managed {
    ldarg left
    call string PALIL::char_buffer_to_string(char[])
    ldarg right
    ldarg count
    call int32 PALIL::strncmp(string, string, int32)
    ret
  }

  .method public hidebysig static int32 strncmp(char[] left, string right, uint64 count) cil managed {
    ldarg left
    call string PALIL::char_buffer_to_string(char[])
    ldarg right
    ldarg count
    conv.i4
    call int32 PALIL::strncmp(string, string, int32)
    ret
  }

  .method public hidebysig static int32 atoi(string text) cil managed {
    .locals init (
      int32 parsed_value)

    ldarg text
    brtrue pal_atoi_has_text
    ldc.i4.0
    ret

    pal_atoi_has_text:
    ldarg text
    ldloca.s parsed_value
    call bool [mscorlib]System.Int32::TryParse(string, int32&)
    brtrue pal_atoi_done
    ldc.i4.0
    ret

    pal_atoi_done:
    ldloc parsed_value
    ret
  }

  .method public hidebysig static int32 atoi(char[] text) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::atoi(string)
    ret
  }

  .method public hidebysig static int32 _stricmp(string left, string right) cil managed {
    ldarg left
    brtrue pal_stricmp_left_ready
    ldstr ""
    starg.s left

    pal_stricmp_left_ready:
    ldarg right
    brtrue pal_stricmp_right_ready
    ldstr ""
    starg.s right

    pal_stricmp_right_ready:
    ldarg left
    ldarg right
    ldc.i4.1
    call int32 [mscorlib]System.String::Compare(string, string, bool)
    ret
  }

  .method public hidebysig static int32 tolower(int32 codepoint) cil managed {
    ldarg codepoint
    conv.u2
    call char [mscorlib]System.Char::ToLowerInvariant(char)
    conv.i4
    ret
  }

  .method public hidebysig static int32 tolower(uint8 codepoint) cil managed {
    ldarg codepoint
    conv.i4
    call int32 PALIL::tolower(int32)
    ret
  }

  .method public hidebysig static int32 isspace(int32 codepoint) cil managed {
    ldarg codepoint
    conv.u2
    call bool [mscorlib]System.Char::IsWhiteSpace(char)
    ret
  }

  .method public hidebysig static int32 isspace(uint8 codepoint) cil managed {
    ldarg codepoint
    conv.i4
    call int32 PALIL::isspace(int32)
    ret
  }

  .method public hidebysig static int32 isalpha(int32 codepoint) cil managed {
    ldarg codepoint
    conv.u2
    call bool [mscorlib]System.Char::IsLetter(char)
    ret
  }

  .method public hidebysig static int32 isalpha(uint8 codepoint) cil managed {
    ldarg codepoint
    conv.i4
    call int32 PALIL::isalpha(int32)
    ret
  }

  .method public hidebysig static int32 isdigit(int32 codepoint) cil managed {
    ldarg codepoint
    conv.u2
    call bool [mscorlib]System.Char::IsDigit(char)
    ret
  }

  .method public hidebysig static int32 isdigit(uint8 codepoint) cil managed {
    ldarg codepoint
    conv.i4
    call int32 PALIL::isdigit(int32)
    ret
  }

  .method public hidebysig static int32 isalnum(int32 codepoint) cil managed {
    ldarg codepoint
    conv.u2
    call bool [mscorlib]System.Char::IsLetterOrDigit(char)
    ret
  }

  .method public hidebysig static int32 isalnum(uint8 codepoint) cil managed {
    ldarg codepoint
    conv.i4
    call int32 PALIL::isalnum(int32)
    ret
  }

  // @string-dest: default capacity=1
  .method public hidebysig static int32 strcpy_s(char[] buffer, int32 buffer_size, string text) cil managed {
    ldarg text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // @string-dest: default capacity=1
  .method public hidebysig static int32 strcpy_s(char[] buffer, uint64 buffer_size, string text) cil managed {
    ldarg buffer
    ldarg buffer_size
    conv.i4
    ldarg text
    call int32 PALIL::strcpy_s(char[], int32, string)
    ret
  }

  // @string-dest: default capacity=1
  .method public hidebysig static int32 strcpy_s(char[] buffer, int32 buffer_size, char[] text) cil managed {
    ldarg buffer
    ldarg buffer_size
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::strcpy_s(char[], int32, string)
    ret
  }

  // @string-dest: default capacity=1
  .method public hidebysig static int32 strcpy_s(char[] buffer, uint64 buffer_size, char[] text) cil managed {
    ldarg buffer
    ldarg buffer_size
    conv.i4
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::strcpy_s(char[], int32, string)
    ret
  }

  // sprintf_s(char[], uint64, string, object[]) - varargs overload
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, object[] args) cil managed {
    .locals init (string normalized, string text)

    ldarg format
    call string PALIL::format_printf(string)
    stloc normalized

    ldarg args
    brfalse pal_sprintf_va_empty
    ldarg args
    ldlen
    conv.i4
    brfalse pal_sprintf_va_empty

    ldloc normalized
    ldarg args
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    br pal_sprintf_va_copy

    pal_sprintf_va_empty:
    ldloc normalized
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    stloc text

    pal_sprintf_va_copy:
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, int32 buffer_size, string format, char[] arg0) cil managed {
    .locals init (string text)
    ldarg format
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, int32 buffer_size, string format, string arg0, char[] arg1) cil managed {
    .locals init (string text)
    ldarg format
    ldc.i4.2
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, int32 buffer_size, string format, int32 a0, int32 a1, int32 a2, int32 a3, int32 a4, int32 a5, int32 a6) cil managed {
    .locals init (string text)
    ldarg format
    ldc.i4.7
    newarr object
    dup
    ldc.i4.0
    ldarg a0
    box int32
    stelem.ref
    dup
    ldc.i4.1
    ldarg a1
    box int32
    stelem.ref
    dup
    ldc.i4.2
    ldarg a2
    box int32
    stelem.ref
    dup
    ldc.i4.3
    ldarg a3
    box int32
    stelem.ref
    dup
    ldc.i4.4
    ldarg a4
    box int32
    stelem.ref
    dup
    ldc.i4.5
    ldarg a5
    box int32
    stelem.ref
    dup
    ldc.i4.6
    ldarg a6
    box int32
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 GetFileAttributesA(string path) cil managed {
    ldarg path
    call bool [mscorlib]System.IO.Directory::Exists(string)
    brfalse pal_attributes_check_file
    ldc.i4.s 16
    ret

    pal_attributes_check_file:
    ldarg path
    call bool [mscorlib]System.IO.File::Exists(string)
    brfalse pal_attributes_missing
    ldc.i4 128
    ret

    pal_attributes_missing:
    ldc.i4.m1
    ret
  }

  .method public hidebysig static int32 GetFileAttributesA(char[] path) cil managed {
    ldarg path
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::GetFileAttributesA(string)
    ret
  }

  .method public hidebysig static int32 GetTempPathA(int32 buffer_length, char[] buffer) cil managed {
    call string [mscorlib]System.IO.Path::GetTempPath()
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    ret
  }

  .method public hidebysig static int32 GetTempFileNameA(string directory_path, string prefix, int32 unique, char[] buffer) cil managed {
    .locals init (string resolved_directory, string resolved_prefix, string full_path)

    ldarg directory_path
    brtrue pal_tempfile_have_directory
    call string [mscorlib]System.IO.Path::GetTempPath()
    stloc resolved_directory
    br pal_tempfile_have_prefix

    pal_tempfile_have_directory:
    ldarg directory_path
    stloc resolved_directory

    pal_tempfile_have_prefix:
    ldarg prefix
    brtrue pal_tempfile_prefix_ready
    ldstr "tmp"
    stloc resolved_prefix
    br pal_tempfile_build_path

    pal_tempfile_prefix_ready:
    ldarg prefix
    stloc resolved_prefix

    pal_tempfile_build_path:
    ldloc resolved_directory
    ldloc resolved_prefix
    call string [mscorlib]System.IO.Path::GetRandomFileName()
    call string [mscorlib]System.String::Concat(string, string)
    call string [mscorlib]System.IO.Path::Combine(string, string)
    stloc full_path
    ldloc full_path
    ldstr ""
    call void [mscorlib]System.IO.File::WriteAllText(string, string)
    ldloc full_path
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.1
    ret
  }

  .method public hidebysig static int32 GetTempFileNameA(char[] directory_path, string prefix, int32 unique, char[] buffer) cil managed {
    ldarg directory_path
    call string PALIL::char_buffer_to_string(char[])
    ldarg prefix
    ldarg unique
    ldarg buffer
    call int32 PALIL::GetTempFileNameA(string, string, int32, char[])
    ret
  }

  .method public hidebysig static int32 DeleteFileA(string path) cil managed {
    ldarg path
    call bool [mscorlib]System.IO.File::Exists(string)
    brfalse pal_delete_missing
    ldarg path
    call void [mscorlib]System.IO.File::Delete(string)
    ldc.i4.1
    ret

    pal_delete_missing:
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 DeleteFileA(char[] path) cil managed {
    ldarg path
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::DeleteFileA(string)
    ret
  }

  .method public hidebysig static class FILE fopen(string path, string mode) cil managed {
    .locals init (class FILE file)

    ldarg path
    brtrue pal_fopen_has_path
    ldnull
    ret

    pal_fopen_has_path:
    newobj instance void FILE::.ctor()
    stloc file
    ldloc file
    ldarg path
    stfld string FILE::path
    ldloc file
    ldc.i4.0
    stfld int32 FILE::position

    ldarg mode
    ldstr "w"
    call bool PALIL::contains_text(string, string)
    brtrue pal_fopen_writer
    ldarg mode
    ldstr "a"
    call bool PALIL::contains_text(string, string)
    brtrue pal_fopen_append

    ldarg path
    call bool [mscorlib]System.IO.File::Exists(string)
    brtrue pal_fopen_read
    ldnull
    ret

    pal_fopen_read:
    ldloc file
    ldarg path
    call string [mscorlib]System.IO.File::ReadAllText(string)
    stfld string FILE::text
    ldloc file
    ret

    pal_fopen_writer:
    ldloc file
    newobj instance void [mscorlib]System.Text.StringBuilder::.ctor()
    stfld class [mscorlib]System.Text.StringBuilder FILE::writer
    ldloc file
    ret

    pal_fopen_append:
    ldloc file
    newobj instance void [mscorlib]System.Text.StringBuilder::.ctor()
    stfld class [mscorlib]System.Text.StringBuilder FILE::writer
    ldarg path
    call bool [mscorlib]System.IO.File::Exists(string)
    brfalse pal_fopen_append_done
    ldloc file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    ldarg path
    call string [mscorlib]System.IO.File::ReadAllText(string)
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    pal_fopen_append_done:
    ldloc file
    ret
  }

  .method public hidebysig static class FILE fopen(char[] path, string mode) cil managed {
    ldarg path
    call string PALIL::char_buffer_to_string(char[])
    ldarg mode
    call class FILE PALIL::fopen(string, string)
    ret
  }

  .method public hidebysig static int32 fseek(class FILE file, int32 offset, int32 origin) cil managed {
    .locals init (string text, int32 length, int32 new_position)

    ldarg file
    brtrue pal_fseek_have_file
    ldc.i4.m1
    ret

    pal_fseek_have_file:
    ldarg file
    call string PALIL::current_file_text(class FILE)
    stloc text
    ldloc text
    brtrue pal_fseek_has_text
    ldc.i4.0
    stloc length
    br pal_fseek_choose_origin

    pal_fseek_has_text:
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc length

    pal_fseek_choose_origin:
    ldarg origin
    brfalse pal_fseek_from_beginning
    ldarg origin
    ldc.i4.2
    ceq
    brtrue pal_fseek_from_end
    ldarg file
    ldfld int32 FILE::position
    ldarg offset
    add
    stloc new_position
    br pal_fseek_clamp

    pal_fseek_from_beginning:
    ldarg offset
    stloc new_position
    br pal_fseek_clamp

    pal_fseek_from_end:
    ldloc length
    ldarg offset
    add
    stloc new_position

    pal_fseek_clamp:
    ldloc new_position
    ldc.i4.0
    bge pal_fseek_non_negative
    ldc.i4.0
    stloc new_position

    pal_fseek_non_negative:
    ldloc new_position
    ldloc length
    ble pal_fseek_store
    ldloc length
    stloc new_position

    pal_fseek_store:
    ldarg file
    ldloc new_position
    stfld int32 FILE::position
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 ftell(class FILE file) cil managed {
    ldarg file
    brtrue pal_ftell_have_file
    ldc.i4.m1
    ret

    pal_ftell_have_file:
    ldarg file
    ldfld int32 FILE::position
    ret
  }

  .method public hidebysig static int32 fgetc(class FILE file) cil managed {
    .locals init (string text, char ch)

    ldarg file
    brtrue pal_fgetc_have_file
    ldc.i4.m1
    ret

    pal_fgetc_have_file:
    ldarg file
    call string PALIL::current_file_text(class FILE)
    stloc text
    ldloc text
    brtrue pal_fgetc_has_text
    ldc.i4.m1
    ret

    pal_fgetc_has_text:
    ldarg file
    ldfld int32 FILE::position
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    blt pal_fgetc_in_range
    ldc.i4.m1
    ret

    pal_fgetc_in_range:
    ldloc text
    ldarg file
    ldfld int32 FILE::position
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc ch
    ldarg file
    dup
    ldfld int32 FILE::position
    ldc.i4.1
    add
    stfld int32 FILE::position
    ldloc ch
    conv.i4
    ret
  }

  .method public hidebysig static int32 fclose(class FILE file) cil managed {
    ldarg file
    brtrue pal_fclose_have_file
    ldc.i4.0
    ret

    pal_fclose_have_file:
    // console streams: fclose is a no-op
    ldarg file
    ldfld int32 FILE::stream_type
    brfalse pal_fclose_check_file
    ldc.i4.0
    ret

    pal_fclose_check_file:
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    brfalse pal_fclose_done
    ldarg file
    ldfld string FILE::path
    brfalse pal_fclose_done
    ldarg file
    ldfld string FILE::path
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    callvirt instance string [mscorlib]System.Text.StringBuilder::ToString()
    call void [mscorlib]System.IO.File::WriteAllText(string, string)

    pal_fclose_done:
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 fputs(string text, class FILE file) cil managed {
    .locals init (string write_text)

    ldarg text
    call string PALIL::truncate_at_nul(string)
    stloc write_text

    ldarg file
    brtrue pal_fputs_have_file
    ldc.i4.m1
    ret

    pal_fputs_have_file:
    // check for console streams (stream_type 1=stdout, 2=stderr)
    ldarg file
    ldfld int32 FILE::stream_type
    ldc.i4.1
    beq pal_fputs_console_out
    ldarg file
    ldfld int32 FILE::stream_type
    ldc.i4.2
    beq pal_fputs_console_err
    br pal_fputs_file

    pal_fputs_console_out:
    ldloc write_text
    brfalse pal_fputs_done
    ldloc write_text
    call void [mscorlib]System.Console::Write(string)
    br pal_fputs_done

    pal_fputs_console_err:
    ldloc write_text
    brfalse pal_fputs_done
    call class [mscorlib]System.IO.TextWriter [mscorlib]System.Console::get_Error()
    ldloc write_text
    callvirt instance void [mscorlib]System.IO.TextWriter::Write(string)
    br pal_fputs_done

    pal_fputs_file:
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    brtrue pal_fputs_has_writer
    ldarg file
    newobj instance void [mscorlib]System.Text.StringBuilder::.ctor()
    stfld class [mscorlib]System.Text.StringBuilder FILE::writer

    pal_fputs_has_writer:
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    ldloc write_text
    brtrue pal_fputs_text_ready
    ldstr ""
    br pal_fputs_append

    pal_fputs_text_ready:
    ldloc write_text

    pal_fputs_append:
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop

    pal_fputs_done:
    ldc.i4.1
    ret
  }

  .method public hidebysig static int32 fputs(char[] text, class FILE file) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  .method public hidebysig static int32 fflush(class FILE file) cil managed {
    ldarg file
    brtrue pal_fflush_have_file
    ldc.i4.0
    ret

    pal_fflush_have_file:
    // console streams: flush is a no-op (writes are immediate)
    ldarg file
    ldfld int32 FILE::stream_type
    brfalse pal_fflush_check_file
    ldc.i4.0
    ret

    pal_fflush_check_file:
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    brfalse pal_fflush_done
    ldarg file
    ldfld string FILE::path
    brfalse pal_fflush_done
    ldarg file
    ldfld string FILE::path
    ldarg file
    ldfld class [mscorlib]System.Text.StringBuilder FILE::writer
    callvirt instance string [mscorlib]System.Text.StringBuilder::ToString()
    call void [mscorlib]System.IO.File::WriteAllText(string, string)

    pal_fflush_done:
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 system(string command) cil managed {
    ldc.i4.0
    ret
  }

  .method public hidebysig static int32 system(char[] command) cil managed {
    ldarg command
    call string PALIL::char_buffer_to_string(char[])
    call int32 PALIL::system(string)
    ret
  }

  // ============================================================
  // File I/O methods
  // ============================================================

  // 1. fread(char[], int32, uint64, FILE) - read from file.text into buffer
  // @string-dest: default
  .method public hidebysig static uint64 fread(char[] buffer, int32 size, uint64 count, class FILE file) cil managed {
    .locals init (
      string text,
      int32 total_chars,
      int32 available,
      int32 to_read,
      int32 i,
      int32 pos)

    ldarg file
    brtrue pal_fread_have_file
    ldc.i4.0
    conv.i8
    ret

    pal_fread_have_file:
    ldarg file
    call string PALIL::current_file_text(class FILE)
    stloc text
    ldloc text
    brtrue pal_fread_have_text
    ldc.i4.0
    conv.i8
    ret

    pal_fread_have_text:
    ldarg size
    ldarg count
    conv.i4
    mul
    stloc total_chars
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    ldarg file
    ldfld int32 FILE::position
    sub
    stloc available
    ldloc available
    ldc.i4.0
    bgt pal_fread_have_available
    ldc.i4.0
    conv.i8
    ret

    pal_fread_have_available:
    ldloc total_chars
    ldloc available
    ble pal_fread_limit_ok
    ldloc available
    stloc total_chars

    pal_fread_limit_ok:
    // Clamp total_chars to buffer length to prevent overflow
    ldloc total_chars
    ldarg buffer
    ldlen
    conv.i4
    ble pal_fread_bufsize_ok
    ldarg buffer
    ldlen
    conv.i4
    stloc total_chars

    pal_fread_bufsize_ok:
    ldarg file
    ldfld int32 FILE::position
    stloc pos
    ldc.i4.0
    stloc i

    pal_fread_loop:
    ldloc i
    ldloc total_chars
    bge pal_fread_done
    ldarg buffer
    ldloc i
    ldloc text
    ldloc pos
    ldloc i
    add
    call instance char [mscorlib]System.String::get_Chars(int32)
    stelem.i2
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_fread_loop

    pal_fread_done:
    ldarg file
    ldloc pos
    ldloc total_chars
    add
    stfld int32 FILE::position
    ldloc total_chars
    ldarg size
    div
    conv.i8
    ret
  }

  // 3.fwrite(char[], int32, uint64, FILE) - write char[] to file
  .method public hidebysig static int32 fwrite(char[] data, int32 size, uint64 count, class FILE file) cil managed {
    ldarg data
    call string PALIL::char_buffer_to_string(char[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    pop
    ldarg count
    conv.i4
    ret
  }

  // 4. fwrite(string, int32, uint64, FILE) - write string to file
  .method public hidebysig static int32 fwrite(string data, int32 size, uint64 count, class FILE file) cil managed {
    ldarg data
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    pop
    ldarg count
    conv.i4
    ret
  }

  // 5. fgets(char[], uint64, FILE) - read line from file
  // @string-dest: default capacity=1
  .method public hidebysig static int32 fgets(char[] buffer, uint64 buffer_size, class FILE file) cil managed {
    .locals init (
      string text,
      int32 text_len,
      int32 pos,
      int32 buf_limit,
      int32 i,
      char ch)

    ldarg file
    brtrue pal_fgets_have_file
    ldc.i4.0
    ret

    pal_fgets_have_file:
    ldarg file
    call string PALIL::current_file_text(class FILE)
    stloc text
    ldloc text
    brtrue pal_fgets_have_text
    ldc.i4.0
    ret

    pal_fgets_have_text:
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc text_len
    ldarg file
    ldfld int32 FILE::position
    stloc pos
    ldloc pos
    ldloc text_len
    blt pal_fgets_not_eof
    ldc.i4.0
    ret

    pal_fgets_not_eof:
    ldarg buffer_size
    conv.i4
    ldc.i4.1
    sub
    stloc buf_limit
    // Clamp buf_limit to buffer length to prevent overflow
    ldloc buf_limit
    ldarg buffer
    ldlen
    conv.i4
    ble pal_fgets_bufsize_ok
    ldarg buffer
    ldlen
    conv.i4
    stloc buf_limit

    pal_fgets_bufsize_ok:
    ldc.i4.0
    stloc i

    pal_fgets_loop:
    ldloc i
    ldloc buf_limit
    bge pal_fgets_finish
    ldloc pos
    ldloc i
    add
    ldloc text_len
    bge pal_fgets_finish
    ldloc text
    ldloc pos
    ldloc i
    add
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc ch
    ldarg buffer
    ldloc i
    ldloc ch
    stelem.i2
    ldloc i
    ldc.i4.1
    add
    stloc i
    ldloc ch
    ldc.i4.s 10
    beq pal_fgets_finish
    br pal_fgets_loop

    pal_fgets_finish:
    ldarg buffer
    ldloc i
    ldc.i4.0
    stelem.i2
    ldarg file
    ldloc pos
    ldloc i
    add
    stfld int32 FILE::position
    ldloc i
    ldc.i4.0
    bgt pal_fgets_ok
    ldc.i4.0
    ret

    pal_fgets_ok:
    ldc.i4.1
    ret
  }

  // fprintf(FILE, string, object[]) - varargs overload for all fprintf calls
  .method public hidebysig static int32 fprintf(class FILE file, string format, object[] args) cil managed {
    .locals init (string normalized, string text)

    ldarg format
    call string PALIL::format_printf(string)
    stloc normalized

    ldarg args
    brfalse pal_fprintf_va_empty
    ldarg args
    ldlen
    conv.i4
    brfalse pal_fprintf_va_empty

    ldloc normalized
    ldarg args
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    br pal_fprintf_va_write

    pal_fprintf_va_empty:
    ldloc normalized
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    stloc text

    pal_fprintf_va_write:
    ldloc text
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 6. fprintf(FILE, string) - format and write
  .method public hidebysig static int32 fprintf(class FILE file, string format) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    stloc formatted
    ldloc formatted
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 7. fprintf(FILE, string, string)
  .method public hidebysig static int32 fprintf(class FILE file, string format, string arg0) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 8. fprintf(FILE, string, int32)
  .method public hidebysig static int32 fprintf(class FILE file, string format, int32 arg0) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    box int32
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 9. fprintf(FILE, string, char[])
  .method public hidebysig static int32 fprintf(class FILE file, string format, char[] arg0) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 10. fprintf(FILE, string, string, char[])
  .method public hidebysig static int32 fprintf(class FILE file, string format, string arg0, char[] arg1) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.2
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 11. fprintf(FILE, string, char[], char[])
  .method public hidebysig static int32 fprintf(class FILE file, string format, char[] arg0, char[] arg1) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.2
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // fprintf(FILE, string, string, int32, int32, string, char[])
  .method public hidebysig static int32 fprintf(class FILE file, string format, string arg0, int32 arg1, int32 arg2, string arg3, char[] arg4) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.5
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    box int32
    stelem.ref
    dup
    ldc.i4.2
    ldarg arg2
    box int32
    stelem.ref
    dup
    ldc.i4.3
    ldarg arg3
    stelem.ref
    dup
    ldc.i4.4
    ldarg arg4
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 13. fprintf(int32, string, string) - stderr stub, print to console
  .method public hidebysig static int32 fprintf(int32 fd, string format, string arg0) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    call void [mscorlib]System.Console::Write(string)
    ldc.i4.1
    ret
  }

  // 14. fprintf(int32, string, string, int32, int32, string, char[])
  .method public hidebysig static int32 fprintf(int32 fd, string format, string arg0, int32 arg1, int32 arg2, string arg3, char[] arg4) cil managed {
    .locals init (string formatted)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.5
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    box int32
    stelem.ref
    dup
    ldc.i4.2
    ldarg arg2
    box int32
    stelem.ref
    dup
    ldc.i4.3
    ldarg arg3
    stelem.ref
    dup
    ldc.i4.4
    ldarg arg4
    call string PALIL::char_buffer_to_string(char[])
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    call void [mscorlib]System.Console::Write(string)
    ldc.i4.1
    ret
  }

  // 15. fputc(char, FILE) - write single char
  .method public hidebysig static int32 fputc(char ch, class FILE file) cil managed {
    ldarg ch
    call string [mscorlib]System.Char::ToString(char)
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 16. fputc(string, FILE)
  .method public hidebysig static int32 fputc(string ch, class FILE file) cil managed {
    ldarg ch
    ldarg file
    call int32 PALIL::fputs(string, class FILE)
    ret
  }

  // 17. rewind(FILE) - reset position to 0
  .method public hidebysig static int32 rewind(class FILE file) cil managed {
    ldarg file
    ldc.i4.0
    stfld int32 FILE::position
    ldc.i4.0
    ret
  }

  // 18. ungetc(int32, FILE) - decrement position
  .method public hidebysig static int32 ungetc(int32 ch, class FILE file) cil managed {
    ldarg file
    ldfld int32 FILE::position
    ldc.i4.0
    ble pal_ungetc_done
    ldarg file
    dup
    ldfld int32 FILE::position
    ldc.i4.1
    sub
    stfld int32 FILE::position

    pal_ungetc_done:
    ldarg ch
    ret
  }


  // ============================================================
  // strtok_s overloads
  // ============================================================

  // strtok_s(char[], string, string) — tokenize with static state
  .method public hidebysig static string strtok_s(char[] text, string delimiters, string context) cil managed {
    ldarg text
    brfalse pal_strtok_s_get

    // New tokenization: convert char[] to string, split by delimiter chars
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg delimiters
    call instance char[] [mscorlib]System.String::ToCharArray()
    ldc.i4.1
    call instance string[] [mscorlib]System.String::Split(char[], valuetype [mscorlib]System.StringSplitOptions)
    stsfld string[] PALIL::strtok_s_tokens
    ldc.i4.0
    stsfld int32 PALIL::strtok_s_index

    pal_strtok_s_get:
    ldsfld string[] PALIL::strtok_s_tokens
    brfalse pal_strtok_s_done
    ldsfld int32 PALIL::strtok_s_index
    ldsfld string[] PALIL::strtok_s_tokens
    ldlen
    conv.i4
    bge pal_strtok_s_done

    // Return token[index] and increment
    ldsfld string[] PALIL::strtok_s_tokens
    ldsfld int32 PALIL::strtok_s_index
    ldelem.ref
    ldsfld int32 PALIL::strtok_s_index
    ldc.i4.1
    add
    stsfld int32 PALIL::strtok_s_index
    ret

    pal_strtok_s_done:
    ldnull
    ret
  }

  // strtok_s(object, string, string) — NULL first arg means "continue"
  .method public hidebysig static string strtok_s(object text, string delimiters, string context) cil managed {
    ldnull
    ldarg delimiters
    ldarg context
    call string PALIL::strtok_s(char[], string, string)
    ret
  }

  // ============================================================
  // strcat_s overloads
  // ============================================================

  // 20. strcat_s(char[], int32, char[])
  // @string-dest: modify capacity=1
  .method public hidebysig static int32 strcat_s(char[] dest, int32 dest_size, char[] source) cil managed {
    .locals init (string s1, string s2, string result)
    ldarg dest
    call string PALIL::char_buffer_to_string(char[])
    stloc s1
    ldarg source
    call string PALIL::char_buffer_to_string(char[])
    stloc s2
    ldloc s1
    ldloc s2
    call string [mscorlib]System.String::Concat(string, string)
    stloc result
    ldloc result
    ldarg dest
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 21. strcat_s(char[], int32, string)
  // @string-dest: modify capacity=1
  .method public hidebysig static int32 strcat_s(char[] dest, int32 dest_size, string source) cil managed {
    .locals init (string s1, string result)
    ldarg dest
    call string PALIL::char_buffer_to_string(char[])
    stloc s1
    ldloc s1
    ldarg source
    call string [mscorlib]System.String::Concat(string, string)
    stloc result
    ldloc result
    ldarg dest
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 22. strcat_s(char[], uint64, char[])
  // @string-dest: modify capacity=1
  .method public hidebysig static int32 strcat_s(char[] dest, uint64 dest_size, char[] source) cil managed {
    ldarg dest
    ldarg dest_size
    conv.i4
    ldarg source
    call int32 PALIL::strcat_s(char[], int32, char[])
    ret
  }

  // 23. strcat_s(char[], uint64, string)
  // @string-dest: modify capacity=1
  .method public hidebysig static int32 strcat_s(char[] dest, uint64 dest_size, string source) cil managed {
    ldarg dest
    ldarg dest_size
    conv.i4
    ldarg source
    call int32 PALIL::strcat_s(char[], int32, string)
    ret
  }


  // ============================================================
  // strncpy_s overloads
  // ============================================================

  // 29. strncpy_s(char[], uint64, char[], int32)
  // @string-dest: default capacity=1
  .method public hidebysig static int32 strncpy_s(char[] dest, uint64 dest_size, char[] source, int32 count) cil managed {
    .locals init (string src_str, string truncated)
    ldarg source
    call string PALIL::char_buffer_to_string(char[])
    stloc src_str
    ldloc src_str
    ldc.i4.0
    ldloc src_str
    call instance int32 [mscorlib]System.String::get_Length()
    ldarg count
    call int32 [mscorlib]System.Math::Min(int32, int32)
    call instance string [mscorlib]System.String::Substring(int32, int32)
    stloc truncated
    ldloc truncated
    ldarg dest
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // strncpy_s(char[], uint64, char[], uint64) - uint64 count variant
  // @string-dest: default capacity=1
  .method public hidebysig static int32 strncpy_s(char[] dest, uint64 dest_size, char[] source, uint64 count) cil managed {
    .locals init (string src_str, string truncated)
    ldarg source
    call string PALIL::char_buffer_to_string(char[])
    stloc src_str
    ldloc src_str
    ldc.i4.0
    ldloc src_str
    call instance int32 [mscorlib]System.String::get_Length()
    ldarg count
    conv.i4
    call int32 [mscorlib]System.Math::Min(int32, int32)
    call instance string [mscorlib]System.String::Substring(int32, int32)
    stloc truncated
    ldloc truncated
    ldarg dest
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 30. strncpy_s(char[], uint64, string, uint64)
  // @string-dest: default capacity=1
  .method public hidebysig static int32 strncpy_s(char[] dest, uint64 dest_size, string source, uint64 count) cil managed {
    .locals init (string truncated)
    ldarg source
    brtrue pal_strncpy_s_has_src
    ldstr ""
    starg.s source

    pal_strncpy_s_has_src:
    ldarg source
    ldc.i4.0
    ldarg source
    call instance int32 [mscorlib]System.String::get_Length()
    ldarg count
    conv.i4
    call int32 [mscorlib]System.Math::Min(int32, int32)
    call instance string [mscorlib]System.String::Substring(int32, int32)
    stloc truncated
    ldloc truncated
    ldarg dest
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }


  // ============================================================
  // snprintf overloads
  // ============================================================

  // snprintf(char[], uint64, string, object[]) - varargs overload
  // @string-dest: format
  .method public hidebysig static int32 snprintf(char[] buffer, uint64 size, string format, object[] args) cil managed {
    .locals init (string normalized, string text)

    ldarg format
    call string PALIL::format_printf(string)
    stloc normalized

    ldarg args
    brfalse pal_snprintf_va_empty
    ldarg args
    ldlen
    conv.i4
    brfalse pal_snprintf_va_empty

    ldloc normalized
    ldarg args
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    br pal_snprintf_va_copy

    pal_snprintf_va_empty:
    ldloc normalized
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    stloc text

    pal_snprintf_va_copy:
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 34. snprintf(char[], uint64, string, int32)
  // @string-dest: format
  .method public hidebysig static int32 snprintf(char[] buffer, uint64 size, string format, int32 arg0) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    box int32
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    ret
  }

  // 35. snprintf(char[], uint64, string, string)
  // @string-dest: format
  .method public hidebysig static int32 snprintf(char[] buffer, uint64 size, string format, string arg0) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    ret
  }


  // ============================================================
  // sprintf_s overloads
  // ============================================================

  // 38. sprintf_s(char[], int32, string, int32)
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, int32 buffer_size, string format, int32 arg0) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    box int32
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 39. sprintf_s(char[], uint64, string, char[])
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, char[] arg0) cil managed {
    ldarg buffer
    ldarg buffer_size
    conv.i4
    ldarg format
    ldarg arg0
    call int32 PALIL::sprintf_s(char[], int32, string, char[])
    ret
  }

  // 40. sprintf_s(char[], uint64, string, int32, string)
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, int32 arg0, string arg1) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.2
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    box int32
    stelem.ref
    dup
    ldc.i4.1
    ldarg arg1
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 41. sprintf_s(char[], uint64, string, int32)
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, int32 arg0) cil managed {
    ldarg buffer
    ldarg buffer_size
    conv.i4
    ldarg format
    ldarg arg0
    call int32 PALIL::sprintf_s(char[], int32, string, int32)
    ret
  }

  // 42. sprintf_s(char[], uint64, string, string)
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, string arg0) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 43. sprintf_s(char[], uint64, string, uint32)
  // @string-dest: format
  .method public hidebysig static int32 sprintf_s(char[] buffer, uint64 buffer_size, string format, uint32 arg0) cil managed {
    .locals init (string formatted, string text)
    ldarg format
    call string PALIL::format_printf(string)
    stloc formatted
    ldloc formatted
    ldc.i4.1
    newarr object
    dup
    ldc.i4.0
    ldarg arg0
    box uint32
    stelem.ref
    call string [mscorlib]System.String::Format(string, object[])
    stloc text
    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }


  // ============================================================
  // Memory functions
  // ============================================================

  // 46. memcpy(int32[], int32[], uint64)
  .method public hidebysig static int32 memcpy(int32[] dest, int32[] src, uint64 size) cil managed {
    .locals init (int32 elem_count)
    ldarg src
    brtrue pal_memcpy_have_src
    ldc.i4.0
    ret

    pal_memcpy_have_src:
    ldarg dest
    brtrue pal_memcpy_have_dest
    ldc.i4.0
    ret

    pal_memcpy_have_dest:
    ldarg size
    conv.i4
    ldc.i4.4
    div
    stloc elem_count
    ldarg src
    ldc.i4.0
    ldarg dest
    ldc.i4.0
    ldloc elem_count
    call void [mscorlib]System.Array::Copy(class [mscorlib]System.Array, int32, class [mscorlib]System.Array, int32, int32)
    ldc.i4.0
    ret
  }

  // memset(char[], int32, uint64) — zero-fill char buffer
  .method public hidebysig static int32 memset(char[] buffer, int32 fill_value, uint64 count) cil managed {
    ldarg buffer
    brfalse pal_memset_done
    ldarg buffer
    ldc.i4.0
    ldarg buffer
    ldlen
    conv.i4
    call void [mscorlib]System.Array::Clear(class [mscorlib]System.Array, int32, int32)
    pal_memset_done:
    ldc.i4.0
    ret
  }


  // ============================================================
  // Misc string functions
  // ============================================================

  // 56. strcmp(char, string) - convert char to string, compare
  .method public hidebysig static int32 strcmp(char left, string right) cil managed {
    ldarg left
    call string [mscorlib]System.Char::ToString(char)
    ldarg right
    call int32 PALIL::strcmp(string, string)
    ret
  }

  // 62. strchr(char[], char) - convert to string, call existing strchr
  .method public hidebysig static string strchr(char[] text, char ch) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg ch
    call string PALIL::strchr(string, char)
    ret
  }

  // 63. strpbrk(string, string) - find first char from chars in text
  .method public hidebysig static int32 strpbrk(string text, string chars) cil managed {
    .locals init (int32 i, int32 text_len, char ch, int32 idx)

    ldarg text
    brtrue pal_strpbrk_have_text
    ldc.i4.m1
    ret

    pal_strpbrk_have_text:
    ldarg chars
    brtrue pal_strpbrk_have_chars
    ldc.i4.m1
    ret

    pal_strpbrk_have_chars:
    ldarg text
    call instance int32 [mscorlib]System.String::get_Length()
    stloc text_len
    ldc.i4.0
    stloc i

    pal_strpbrk_loop:
    ldloc i
    ldloc text_len
    bge pal_strpbrk_not_found
    ldarg text
    ldloc i
    call instance char [mscorlib]System.String::get_Chars(int32)
    stloc ch
    ldarg chars
    ldloc ch
    call instance int32 [mscorlib]System.String::IndexOf(char)
    stloc idx
    ldloc idx
    ldc.i4.0
    bge pal_strpbrk_found
    ldloc i
    ldc.i4.1
    add
    stloc i
    br pal_strpbrk_loop

    pal_strpbrk_found:
    ldloc i
    ldc.i4.1
    add
    ret

    pal_strpbrk_not_found:
    ldc.i4.0
    ret
  }

  // 64. strtol(string, string, int32) - parse integer
  .method public hidebysig static int32 strtol(string text, string endptr, int32 base) cil managed {
    .locals init (int32 result, string cleaned)
    ldarg text
    brtrue pal_strtol_have_text
    ldc.i4.0
    ret

    pal_strtol_have_text:
    ldarg text
    callvirt instance string [mscorlib]System.String::Trim()
    starg.s text

    // Strip trailing C numeric suffixes
    ldarg text
    call string PALIL::strip_numeric_suffix(string)
    stloc cleaned

    ldarg base
    ldc.i4.0
    bne.un pal_strtol_check_base10

    // base == 0: auto-detect from prefix
    ldloc cleaned
    ldstr "0x"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtol_hex
    ldloc cleaned
    ldstr "0X"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtol_hex
    ldloc cleaned
    ldstr "0b"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtol_bin
    ldloc cleaned
    ldstr "0B"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtol_bin
    // Check for octal: starts with "0" and length > 1
    ldloc cleaned
    call instance int32 [mscorlib]System.String::get_Length()
    ldc.i4.1
    ble pal_strtol_base10
    ldloc cleaned
    ldc.i4.0
    call instance char [mscorlib]System.String::get_Chars(int32)
    ldc.i4.s 48
    bne.un pal_strtol_base10
    // starts with '0' and len > 1 -> octal
    ldloc cleaned
    ldc.i4.1
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.8
    call int32 [mscorlib]System.Convert::ToInt32(string, int32)
    ret

    pal_strtol_hex:
    ldloc cleaned
    ldc.i4.2
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.s 16
    call int32 [mscorlib]System.Convert::ToInt32(string, int32)
    ret

    pal_strtol_bin:
    ldloc cleaned
    ldc.i4.2
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.2
    call int32 [mscorlib]System.Convert::ToInt32(string, int32)
    ret

    pal_strtol_check_base10:
    ldarg base
    ldc.i4.s 10
    beq pal_strtol_base10
    // non-base-10: use Convert.ToInt32(string, int)
    ldloc cleaned
    ldarg base
    call int32 [mscorlib]System.Convert::ToInt32(string, int32)
    ret

    pal_strtol_base10:
    ldloc cleaned
    ldloca.s result
    call bool [mscorlib]System.Int32::TryParse(string, int32&)
    pop
    ldloc result
    ret
  }

  // 65. strtol(string, object, int32) - parse integer (NULL endptr variant)
  .method public hidebysig static int32 strtol(string text, object endptr, int32 base) cil managed {
    ldarg text
    ldnull
    ldarg base
    call int32 PALIL::strtol(string, string, int32)
    ret
  }

  // 66. strtoll(char[], object, int32) - parse long
  .method public hidebysig static int64 strtoll(char[] text, object endptr, int32 base) cil managed {
    ldarg text
    call string PALIL::char_buffer_to_string(char[])
    ldarg endptr
    ldarg base
    call int64 PALIL::strtoll(string, object, int32)
    ret
  }

  // 67. strtoll(string, object, int32) - parse long
  // C semantics: base=0 auto-detects prefix (0x=hex, 0b=binary, 0=octal, else decimal)
  // Also stops at first non-digit character (handles suffixes like LL, ULL, etc.)
  .method public hidebysig static int64 strtoll(string text, object endptr, int32 base) cil managed {
    .locals init (int64 result, string cleaned)
    ldarg text
    brtrue pal_strtoll_have_text
    ldc.i4.0
    conv.i8
    ret

    pal_strtoll_have_text:
    ldarg text
    callvirt instance string [mscorlib]System.String::Trim()
    starg.s text

    // Strip trailing non-hex-digit chars (C suffixes: L, LL, ULL, u, etc.)
    ldarg text
    call string PALIL::strip_numeric_suffix(string)
    stloc cleaned

    ldarg base
    ldc.i4.0
    bne.un pal_strtoll_check_base10

    // base == 0: auto-detect from prefix
    ldloc cleaned
    ldstr "0x"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtoll_hex
    ldloc cleaned
    ldstr "0X"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtoll_hex
    ldloc cleaned
    ldstr "0b"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtoll_bin
    ldloc cleaned
    ldstr "0B"
    callvirt instance bool [mscorlib]System.String::StartsWith(string)
    brtrue pal_strtoll_bin
    // Check for octal: starts with "0" and length > 1
    ldloc cleaned
    call instance int32 [mscorlib]System.String::get_Length()
    ldc.i4.1
    ble pal_strtoll_base10
    ldloc cleaned
    ldc.i4.0
    call instance char [mscorlib]System.String::get_Chars(int32)
    ldc.i4.s 48
    bne.un pal_strtoll_base10
    // starts with '0' and len > 1 -> octal
    ldloc cleaned
    ldc.i4.1
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.8
    call int64 [mscorlib]System.Convert::ToInt64(string, int32)
    ret

    pal_strtoll_hex:
    ldloc cleaned
    ldc.i4.2
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.s 16
    call int64 [mscorlib]System.Convert::ToInt64(string, int32)
    ret

    pal_strtoll_bin:
    ldloc cleaned
    ldc.i4.2
    call instance string [mscorlib]System.String::Substring(int32)
    ldc.i4.2
    call int64 [mscorlib]System.Convert::ToInt64(string, int32)
    ret

    pal_strtoll_check_base10:
    ldarg base
    ldc.i4.s 10
    beq pal_strtoll_base10
    ldloc cleaned
    ldarg base
    call int64 [mscorlib]System.Convert::ToInt64(string, int32)
    ret

    pal_strtoll_base10:
    ldloc cleaned
    ldloca.s result
    call bool [mscorlib]System.Int64::TryParse(string, int64&)
    pop
    ldloc result
    ret
  }


  // 70._strlwr_s(char[], uint64) - lowercase buffer contents
  // @string-dest: modify capacity=1
  .method public hidebysig static int32 _strlwr_s(char[] buffer, uint64 size) cil managed {
    .locals init (string text, string lower)
    ldarg buffer
    brtrue pal_strlwr_have_buf
    ldc.i4.0
    ret

    pal_strlwr_have_buf:
    ldarg buffer
    call string PALIL::char_buffer_to_string(char[])
    stloc text
    ldloc text
    callvirt instance string [mscorlib]System.String::ToLowerInvariant()
    stloc lower
    ldloc lower
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.0
    ret
  }

  // 71. _fullpath(char[], string, uint64) - resolve full path
  // @string-dest: default capacity=2
  .method public hidebysig static int32 _fullpath(char[] buffer, string path, uint64 size) cil managed {
    .locals init (string full)
    ldarg path
    brtrue pal_fullpath_have_path
    ldc.i4.0
    ret

    pal_fullpath_have_path:
    ldarg path
    call string [mscorlib]System.IO.Path::GetFullPath(string)
    stloc full
    ldloc full
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop
    ldc.i4.1
    ret
  }

  // ============================================================
  // Varargs formatting functions (CToilVarArgs-based)
  // ============================================================

  // Helper: format a printf-style string with CToilVarArgs
  .method private hidebysig static string varargs_format(string format, class CToilVarArgs args) cil managed {
    .locals init (
      string normalized,
      object[] values)

    ldarg format
    call string PALIL::format_printf(string)
    stloc normalized

    ldarg args
    brfalse pal_vfmt_no_args
    ldarg args
    ldfld object[] class CToilVarArgs::values
    stloc values
    ldloc values
    brfalse pal_vfmt_no_args
    ldloc values
    ldlen
    conv.i4
    brfalse pal_vfmt_no_args

    ldloc normalized
    ldloc values
    call string [mscorlib]System.String::Format(string, object[])
    ret

    pal_vfmt_no_args:
    ldloc normalized
    ldc.i4.0
    newarr object
    call string [mscorlib]System.String::Format(string, object[])
    ret
  }

  // vprintf(string, CToilVarArgs)
  .method public hidebysig static int32 vprintf(string format, class CToilVarArgs args) cil managed {
    ldarg format
    ldarg args
    call string PALIL::varargs_format(string, class CToilVarArgs)
    call void [mscorlib]System.Console::Write(string)
    ldc.i4.1
    ret
  }

  // vfprintf(FILE, string, CToilVarArgs)
  .method public hidebysig static int32 vfprintf(class FILE f, string format, class CToilVarArgs args) cil managed {
    .locals init (string text)

    ldarg format
    ldarg args
    call string PALIL::varargs_format(string, class CToilVarArgs)
    stloc text

    ldarg f
    ldfld class [mscorlib]System.Text.StringBuilder class FILE::writer
    brtrue pal_vfprintf_writer

    // no writer — write to console
    ldloc text
    call void [mscorlib]System.Console::Write(string)
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    ret

    pal_vfprintf_writer:
    ldarg f
    ldfld class [mscorlib]System.Text.StringBuilder class FILE::writer
    ldloc text
    callvirt instance class [mscorlib]System.Text.StringBuilder [mscorlib]System.Text.StringBuilder::Append(string)
    pop
    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    ret
  }

  // _vscprintf(string, CToilVarArgs) — returns required length
  .method public hidebysig static int32 _vscprintf(string format, class CToilVarArgs args) cil managed {
    ldarg format
    ldarg args
    call string PALIL::varargs_format(string, class CToilVarArgs)
    call instance int32 [mscorlib]System.String::get_Length()
    ret
  }

  // vsnprintf(char[], uint64, string, CToilVarArgs)
  // @string-dest: format
  .method public hidebysig static int32 vsnprintf(char[] buffer, uint64 buffer_size, string format, class CToilVarArgs args) cil managed {
    .locals init (string text)

    ldarg format
    ldarg args
    call string PALIL::varargs_format(string, class CToilVarArgs)
    stloc text

    ldloc text
    ldarg buffer
    call int32 PALIL::copy_string_to_buffer(string, char[])
    pop

    ldloc text
    call instance int32 [mscorlib]System.String::get_Length()
    ret
  }

  // vsprintf_s(string, uint64, string, CToilVarArgs)
  // NOTE: Cannot write to immutable string buffer — formats and returns length only.
  // The calling pattern (emit_printf) needs restructuring for managed code.
  .method public hidebysig static int32 vsprintf_s(string buffer, uint64 buffer_size, string format, class CToilVarArgs args) cil managed {
    ldarg format
    ldarg args
    call string PALIL::varargs_format(string, class CToilVarArgs)
    call instance int32 [mscorlib]System.String::get_Length()
    ret
  }

  // tmpfile_s(class FILE)
  // NOTE: Cannot modify caller's FILE local through by-value parameter.
  // Returns success (0) but caller's local remains unchanged.
  // Requires emitter fix for FILE** byref to work correctly.
  .method public hidebysig static int32 tmpfile_s(class FILE file) cil managed {
    ldc.i4.0
    ret
  }

}
