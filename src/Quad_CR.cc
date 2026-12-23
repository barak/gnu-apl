/*
    This file is part of GNU APL, a free implementation of the
    ISO/IEC Standard 13751, "Programming Language APL, Extended"

    Copyright © 2008-2026  Dr. Jürgen Sauermann

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/** @file
*/

#include <sys/time.h>

#include "Bif_F12_EQUIV.hh"
#include "Bif_F12_TAKE_DROP.hh"
#include "DerivedFunction.hh"
#include "IndexExpr.hh"
#include "InputFile.hh"
#include "Prefix.hh"
#include "StateIndicator.hh"
#include "UserFunction.hh"
#include "CDR.hh"
#include "CRC32.hh"
#include "Macro.hh"
#include "PointerCell.hh"
#include "Quad_CR.hh"
#include "Quad_TF.hh"
#include "Symbol.hh"
#include "SystemVariable.hh"
#include "Tokenizer.hh"
#include "UCS_string.hh"
#include "Workspace.hh"

//════════════════════════════════════════════════════════════════════════════
const FunctionGroup::function_info Quad_CR::subfunction_infos[] =
{
#define crdef(N, name, comm_2)   { N, #name, "", comm_2, -1 },
#include "Quad_CR.def"
};
//════════════════════════════════════════════════════════════════════════════
Quad_CR::Quad_CR()
 : QuadFunction(TOK_Quad_CR)
{
   // note: ⎕CR is instantiated twice, once for the static Quad_CR::fun,
   // and once in Workspace::Workspace() fotr macro support
   //
enum { count = sizeof(subfunction_infos) / sizeof(*subfunction_infos) };
   init_function_group(subfunction_infos, count, "⎕CR");
}
//────────────────────────────────────────────────────────────────────────────
Token
Quad_CR::eval_B(cValue_R B) const
{
   if (B.element_count())                    // the normal case
      {
        const bool discard = UserPreferences::uprefs.discard_indentation;
        return do_eval_B(B, discard);
      }

   if (B.is_character_cell(0))   // ⎕CR ''
      {
        return list_functions(CERR);
      }

   if (B.is_integer_cell(0))     // ⎕CR ⍬
      {
        return list_mappings(CERR);
      }
   DOMAIN_ERROR;
}
//────────────────────────────────────────────────────────────────────────────
Token
Quad_CR::eval_AB(cValue_R A, cValue_R B) const
{
const sAxis subfunction = value_to_subfun(A);

   if (subfunction == 45)   // filter (= return B)
      {
        do_CR45(B);
        return Token(TOK_APL_VALUE1, CLONE(&B, LOC));
      }

   if (subfunction == 55)   // pushes )SI entries
      {
        return do_CR55(B);
      }

PrintContext pctx = Workspace::get_PrintContext(PST_NONE);
Value_P Z = do_CR(subfunction, B, pctx);
   Z->check_value(LOC);
   return Token(TOK_APL_VALUE1, Z);
}
//────────────────────────────────────────────────────────────────────────────
Token
Quad_CR::eval_AXB(cValue_R A, cValue_R X, cValue_R B) const
{
const sAxis a = value_to_subfun(A);
FrameStyle frame_style;
PrintContext pctx = Workspace::get_PrintContext(PST_NONE);
#define FRAME(f)   pctx.set_style(PR_ ## f); frame_style = FS_ ## f; break;
   switch(a)
      {
        case  0: FRAME(APL)
        case  1: FRAME(APL_FUN)
        case  2: FRAME(BOXED_CHAR)
        case  3: FRAME(BOXED_GRAPHIC)
        case  4: FRAME(BOXED_GRAPHIC)
        case  7: FRAME(BOXED_THIN)
        case  8: FRAME(BOXED_THIN)
        case  9: FRAME(BOXED_DOUBLE)
        case 20: FRAME(NARS)
        case 21: FRAME(NARS_THIN)
        case 22: FRAME(NARS_DOUBLE)
        case 23: FRAME(NARS)
        case 24: FRAME(NARS_THIN)
        case 25: FRAME(NARS_DOUBLE)
        case 29: // strings are quoted, not framed, so user-defined frame
                 // characters do not fit (Bugs37 #58)
                 MORE_ERROR() << "A ⎕CR[X] B: style 29 (quoted strings) "
                                 "has no user-defined frame characters";
                 DOMAIN_ERROR;
        case 46: FRAME(PLAIN_THIN)
        case 47: FRAME(PLAIN_THICK)
        default: MORE_ERROR() << "A ⎕CR[X] B with invalid subfunction A (="
                              << a << ")";
                 DOMAIN_ERROR;
      }
#undef FRAME

   // valid style
   //
   if (X.get_rank() != 1)
      {
        MORE_ERROR() << "A ⎕CR[X] B with non-vector X";
        RANK_ERROR;
      }

   // empty X means: return the frame chars for the subfunction
   //
UCS_string frame_chars = frame_styles()[frame_style];
   if (X.element_count() == 0)
      {
        Value_P Z(frame_chars, LOC);
        return Token(TOK_APL_VALUE1, Z);
      }

   if (X.element_count() > frame_chars.ssize())
      {
        MORE_ERROR() << "A ⎕CR[X] B with too long X (max. is "
                     << frame_chars.size() << ")";
        LENGTH_ERROR;
      }

   // fill in items present in X
   //
   loop(e, X.element_count())
       {
         Cell cache;
         frame_chars[e] = X.get_cravel(e, cache).get_char_value();
       }

Value_P Z = draw_B_boxed(B, pctx, extra_frame(a), frame_chars);
   return Token(TOK_APL_VALUE1, Z);
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_CR::do_CR(APL_Integer a, cValue_R B, PrintContext pctx)
{
   // some functions a have an inverse (which has its own number, but can
   // also be specified as -a
   //
   if (a < 0)   switch(a)
      {
        case  -5: a = 13;   break;
        case  -6: a = 13;   break;
        case -13: a =  6;   break;
        case -12: a = 11;   break;
        case -11: a = 12;   break;
        case -14: a = 15;   break;
        case -15: a = 14;   break;
        case -16: a = 17;   break;
        case -17: a = 16;   break;
        case -18: a = 19;   break;
        case -19: a = 18;   break;
        case -33: a = 34;   break;
        case -34: a = 33;   break;
        case -35: a = 36;   break;
        case -36: a = 35;   break;
        case -38: a = 39;   break;
        case -39: a = 38;   break;
        case -40: a = 41;   break;
        case -41: a = 40;   break;
        default: MORE_ERROR() << "A ⎕CR B with invalid subfunction A < 0";
                 DOMAIN_ERROR;
      }

FrameStyle frame_style = FS_APL;
   switch(a)
      {
/// a local shortcut for the various frame variants of ⎕CR: the print style
/// x (for everything but the frames) and the frame style fs
#define FRAME(f)   pctx.set_style(PR_ ## f); frame_style = FS_ ## f; break;

        case  0: FRAME(APL)
        case  1: FRAME(APL_FUN)
        case  2: FRAME(BOXED_CHAR)     // ASCII chars
        case  3: FRAME(BOXED_GRAPHIC)
        case  4: FRAME(BOXED_GRAPHIC)  // extra frame
        case  5:                               // byte-vector → HEX
        case  6: return do_CR5_6(a, B);        // byte-vector → hex
        case  7: FRAME(BOXED_THIN)
        case  8: FRAME(BOXED_THIN)     // extra frame
        case  9: FRAME(BOXED_DOUBLE)
        case 10: return do_CR10(B);
        case 11: return do_CR11(B);            // Value → CDR conversion
        case 12: return do_CR12(B);            // CDR → Value conversion
        case 13: return do_CR13(B);            // hex → byte-vector
        case 14: return do_CR14(B);            // Value → CDR → hex conversion
        case 15: return do_CR15(B);            // hex → CDR → Value conversion
        case 16: return do_CR16(B);            // byte vector → base64, RFC 4648
        case 17: return do_CR17(B);            // base64 → byte vector, RFC 4648
        case 18: return do_CR18(B);            // UCS → UTF8 byte vector
        case 19: return do_CR19(B);            // UTF8 byte vector → UCS string
        case 20: FRAME(NARS)
        case 21: FRAME(NARS_THIN)
        case 22: FRAME(NARS_DOUBLE)
        case 23: FRAME(NARS)           // extra frame
        case 24: FRAME(NARS_THIN)      // extra frame
        case 25: FRAME(NARS_DOUBLE)    // extra frame
        case 26: return do_CR26(B);            // Cell types
        case 27:                               // value as int
        case 28: return do_CR27_28(a, B);      // value2 as int
        case 29: FRAME(BOXED_QUOTED)    // extra frame
        case 30: return do_CR30(B);            // conform B (for ⍤ macro)
        case 31:                               // ⎕INP helper
        case 32: return do_CR31_32(a, B);      // ⎕INP helper
        case 33: return do_CR33(B);            // TV to TLV byte vector
        case 34: return do_CR34(B);            // TLV byte vector to TV
        case 35: return do_CR35(B);            // lines to nested strings
        case 36: return do_CR36(B);            // nested strings to lines
        case 37: return do_CR37(B);            // ⎕CR B but extra spaces kept
        case 38: return do_CR38(B);            // plain →  structure
        case 39: return do_CR39(B);            // structure → plain
        case 40: return do_CR40(B);            // boolean → packed
        case 41: return do_CR41(B);            // packed → boolean
        case 42: return do_CR42_43(B, false);  // tokenize B
        case 43: return do_CR42_43(B, true);   // parse B
        case 44: return do_CR44(B);            // decode token tags
        case 46: FRAME(PLAIN_THIN)
        case 47: FRAME(PLAIN_THICK)
        case 48: return do_CR48(B);            // ravel packing type as scalar
        case 49: return do_CR49(B);            // packing threshold as scalar
        case 50:                               // int (elementwise) → HEX
        case 51: return do_CR50_51(a, B);      // int (elementwise) → hex
        case 52: return do_CR52(B);            // byte vector → CRC32
        case 53: return do_CR53(B);            // byte vector → CRC32 hex string
        case 54: return do_CR54(B);            // )SI entry → ∆TMP_N
        case 55: MORE_ERROR() << "55 ⎕CR B must be called dyadically";
                 DOMAIN_ERROR;

        default: MORE_ERROR() << "A ⎕CR B with invalid subfunction A (="
                              << a << ")";
                 DOMAIN_ERROR;
#undef FRAME
      }

   // common code for ⎕CR variants that only differ by their frames...
   //
const UCS_string & frame_chars = frame_styles()[frame_style];
   return draw_B_boxed(B, pctx, extra_frame(a), frame_chars);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::draw_B_boxed(cValue_R B, PrintContext pctx, bool extra,
                      const UCS_string & frame_chars)
{
   if (extra && !B.is_simple_scalar())
      {
        // we print the extra frame around B by printing ⊂B instead of B
        //
        Value_P Z(LOC);                      // a nested scalar
        Value_P Zsub = B.clone(LOC); 
        Z->next_ravel_Pointer(Zsub.get());   // Z ← ⊂B
        Z->check_value(LOC);
        PrintBuffer pb(*Z, pctx, frame_chars, 0);
        return Value_P(pb, LOC);
      }
   else   // no extra frame
      {
         PrintBuffer pb(B, pctx, frame_chars, 0);
         return Value_P(pb, LOC);
      }
}
//────────────────────────────────────────────────────────────────────────────
const UCS_string_vector &
Quad_CR::frame_styles()
{
   // the frame characters (see PrintBuffer::Frame_char) of each FrameStyle:
   // the 81 line-drawing characters, followed by the decorators and options.
   //
   // The line-drawing character FC_Nn_Ee_Ss_Ww is at position 27n + 9e + 3s
   // + w, where n, e, s, and w are 0 (leg absent), 1 (leg in line style 1,
   // the inner frames), or 2 (leg in line style 2, the outer frame). Below,
   // each line holds the 9 characters for one n and e: s,w = 00 01 02 10 11
   // 12 20 21 22. A · means: no character (no legs, Unicode has no such
   // character, or the line style is not used); it is drawn as a blank.
   //
   // line style 1: ASCII (IBM APL2 DISPLAY workspace)
static const char * LINES_ASCII =
   "·-·|.····"   // N0 E0
   "--·.+····"   // N0 E1
   "·········"   // N0 E2
   "|'·|+····"   // N1 E0
   "'+·++····"   // N1 E1
   "·········"   // N1 E2
   "·········"   // N2 E0
   "·········"   // N2 E1
   "·········";  // N2 E2

   // line style 1: thin
static const char * LINES_THIN =
   "·╴·╷┐····"   // N0 E0
   "╶─·┌┬····"   // N0 E1
   "·········"   // N0 E2
   "╵┘·│┤····"   // N1 E0
   "└┴·├┼····"   // N1 E1
   "·········"   // N1 E2
   "·········"   // N2 E0
   "·········"   // N2 E1
   "·········";  // N2 E2

   // line style 1: thick
static const char * LINES_THICK =
   "·╸·╻┓····"   // N0 E0
   "╺━·┏┳····"   // N0 E1
   "·········"   // N0 E2
   "╹┛·┃┫····"   // N1 E0
   "┗┻·┣╋····"   // N1 E1
   "·········"   // N1 E2
   "·········"   // N2 E0
   "·········"   // N2 E1
   "·········";  // N2 E2

   // line style 1: thick, line style 2: double
static const char * LINES_THICK_DOUBLE =
   "·╸·╻┓···╗"   // N0 E0
   "╺━·┏┳····"   // N0 E1
   "··═···╔·╦"   // N0 E2
   "╹┛·┃┫····"   // N1 E0
   "┗┻·┣╋····"   // N1 E1
   "·········"   // N1 E2
   "··╝···║·╣"   // N2 E0
   "·········"   // N2 E1
   "╚·╩···╠·╬";  // N2 E2

   // the decorators and options: ↓→∼+ϵ⊖⌽( (blank: none).
   // # instead of ↓ and → means: the axis lengths (NARS style).
   //
static const char * NO_DECOR = "        ";
static const char * DECOR    = "↓→∼+ϵ⊖⌽ ";
static const char * NARS     = "##∼+ϵ⊖⌽ ";

   // 0 for the line-drawing characters means: no frames at all
   //
static const char * styles[FS_COUNT][2] =
   {
     //  line-drawing         decorators
     { 0,                  NO_DECOR },   // FS_APL
     { 0,                  NO_DECOR },   // FS_APL_FUN
     { LINES_ASCII,        DECOR    },   // FS_BOXED_CHAR
     { LINES_THICK,        DECOR    },   // FS_BOXED_GRAPHIC
     { LINES_THIN,         DECOR    },   // FS_BOXED_THIN
     { LINES_THICK_DOUBLE, DECOR    },   // FS_BOXED_DOUBLE
     { LINES_THICK,        DECOR    },   // FS_BOXED_QUOTED
     { LINES_THIN,         NO_DECOR },   // FS_PLAIN_THIN
     { LINES_THICK,        NO_DECOR },   // FS_PLAIN_THICK
     { LINES_THICK,        NARS     },   // FS_NARS
     { LINES_THIN,         NARS     },   // FS_NARS_THIN
     { LINES_THICK_DOUBLE, NARS     },   // FS_NARS_DOUBLE
   };

   // initialized on the first call (thread-safe since C++11)
   //
static const UCS_string_vector frame_chars = []()
   {
     UCS_string_vector ret;
     loop(fs, FS_COUNT)
        {
          const char * lines = styles[fs][0];
          UCS_string chars = lines ? UCS_string(UTF8_string(lines))
                                   : UCS_string(PrintBuffer::FC_LINES_COUNT,
                                                UNI_SPACE);
          Assert(chars.size() == PrintBuffer::FC_LINES_COUNT);
          loop(c, chars.size())   // · (no character) → blank
             if (chars[c] == Unicode(0x00B7))   chars[c] = UNI_SPACE;
          chars << UCS_string(UTF8_string(styles[fs][1]));
          Assert(chars.size() == PrintBuffer::FC_COUNT);
          ret.push_back(chars);
        }
     return ret;
   }();

   return frame_chars;
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::figure_default(const cValue * value, Unicode & default_char,
                        APL_Integer & default_int)
{
ShapeItem zeroes = 0;
ShapeItem blanks = 0;
   loop(v, value->nz_element_count())
      {
        Cell cache;
        const Cell & cell = value->get_cravel(v, cache);
        if (cell.is_integer_cell())
           {
             if (cell.get_int_value() == 0)   ++zeroes;
           }
        else if (cell.is_character_cell())
           {
             if (cell.get_char_value() == UNI_SPACE)   ++blanks;
           }
      }

   return zeroes >= blanks;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR11(cValue_R B)
{
CDR_string cdr;
   CDR::to_CDR(cdr, &B);

const ShapeItem len = cdr.size();
Value_P Z(len, LOC);
   loop(l, len)
       Z->next_ravel_Char(Unicode(0xFF & cdr[l]));

   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR12(cValue_R B)
{
   if (B.get_rank() > 1)   RANK_ERROR;

CDR_string cdr;
   loop(b, B.element_count())
       cdr.push_back(B.get_byte_value(b));

Value_P Z = CDR::from_CDR(cdr, LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_CR::do_CR13(cValue_R B)
{
   // hex → Value conversion. 2 characters per byte in B, therefore
   // last axis of B must have even length.
   //
   if (B.get_cols() & 1)   LENGTH_ERROR;

Shape shape_Z(B.get_shape());
   shape_Z.set_shape_item(B.get_rank() - 1, (B.get_cols() + 1)/ 2);

Value_P Z(shape_Z, LOC);
ShapeItem bI = 0;
   loop(z, Z->element_count())
       {
         const int n1 = nibble(B.get_char_value(bI++));
         const int n2 = nibble(B.get_char_value(bI++));
         if (n1 < 0 || n2 < 0)   DOMAIN_ERROR;
         Z->next_ravel_Char(Unicode(16*n1 + n2));
       }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR35(cValue_R B)
{
   // B must be a true string (is_char_vector() == 1) that MAY contain
   // \n which then separates different lines. The \n are removed and
   // the result is a (nested) vector containing all lines.

   if (B.get_rank() != 1)   RANK_ERROR;

const ShapeItem len_B = B.element_count();
   if (len_B == 0)
      {
        Value_P Z1 = Str0(LOC);   // Z1←''
        Value_P Z(1, LOC);
        Z->next_ravel_Pointer(Z1.get());
        Z->check_value(LOC);
        return Z;
      }

ShapeItem lf_count = 0;
   loop(b, len_B)
       {
         if (B.get_char_value(b) == UNI_LF)   ++lf_count;
       }

   if (B.get_char_value(len_B - 1) != UNI_LF)   ++lf_count;

Value_P Z(lf_count, LOC);
UCS_string line;

   loop(b, len_B)
       {
         const Unicode uni = B.get_char_value(b);
         if (uni == UNI_LF)
            {
              Value_P Zb(line, LOC);
              Z->next_ravel_Pointer(Zb.get());
              line.clear();
            }
         else
            {
              line << uni;
            }
       }

   if (line.size())   // incomplete last line
      {
        Value_P Zb(line, LOC);
        Z->next_ravel_Pointer(Zb.get());
        line.clear();
      }

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::check_duplicate_member(Value & Z, const UCS_string & name)
{
   // member names are the keys of an associative array and must be unique
   // (Bugs37 #41)
   //
   if (Z.get_member_data(name))
      {
        MORE_ERROR() << "38 ⎕CR B: duplicate member name " << name
                     << " in B";
        DOMAIN_ERROR;
      }
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::members_are_names(const cValue & value)
{
   // return true if structured value is non-empty and all its member names
   // are APL identifiers. Not recursive: every sub-structure is checked
   // when do_CR10_structured() writes it, so that only a sub-structure
   // that cannot be written member by member is written as one line.
   //
   if (value.get_rank() != 2 || value.get_cols() != 2)   return false;

bool empty = true;
   loop(r, value.get_rows())
       {
         Cell cache_m;
         const Cell & member_cell = value.get_cravel(2*r, cache_m);
         if (member_cell.is_integer_cell())   continue;   // unused row
         empty = false;

         Value_P name_v = member_cell.try_pointer_value();
         if (!name_v || !name_v->is_char_string())   return false;
         const UCS_string name(*name_v);
         if (name.size() == 0)   return false;
         if (!Avec::is_first_symbol_char(name[0]))   return false;
         loop(n, name.size())
            if (!Avec::is_symbol_char(name[n]))   return false;
       }

   return !empty;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::do_CR10_variable(UCS_string_vector & result,
                          const UCS_string & var_name,
                          const cValue * value)
{
   // avoid any disturbances by ⎕FC (Format Control).
   //
   Workspace::push_FC();

   // the NAME.member←value form below requires that all member names are
   // APL identifiers, and it produces no line at all for an empty
   // structure. Otherwise use the 2 ⎕TF form NAME←38⎕CR... Bugs37 #18.
   // NAME may be a member (e.g. SI.locals←38⎕CR... for a member with a
   // member ⍵), so that only that member is written in one line.
   //
   // an empty structure (which has no members to assign) as NAME←38⎕CR 8
   //
   if (value->is_structured() && value->get_member_count() == 0)
      {
        UCS_string line(var_name);
        line << UTF8_string("←38⎕CR 8");
        result.push_back(line);
        Workspace::pop_FC();   // restore ⎕FC
        return;
      }

   if (value->is_member() && !members_are_names(*value))
      {
        const Token tok = Quad_TF::tf2_var(var_name, *value);
        if (tok.get_Class() == TC_VALUE &&
            tok.get_apl_val()->is_char_string() &&
            tok.get_apl_val()->element_count())
           {
             result.push_back(UCS_string(*tok.get_apl_val()));
             Workspace::pop_FC();   // restore ⎕FC
             return;   // OK
           }
      }

   if (value->is_member())   // structured variable
      {
        if (const char * error = do_CR10_structured(result, var_name, value))
           {
             CERR << "could not )DUMP structured variable " << var_name
                  << ": " << error
                  << "\n)DUMPing it as regular variable instead..." << endl;
             goto not_structured;
           }

        Workspace::pop_FC();   // restore ⎕FC
        return;   // OK
      }

not_structured:

#define PUSH_TEXT result.push_back(text);   text.clear();
#define TMP_VAR_PREFIX "⍙¯_"
#define TMP_VAR_SUFFIX "_∆¯"
#define TMP_VAR(d)   TMP_VAR_PREFIX << int(d) << TMP_VAR_SUFFIX

UCS_string text;
const ShapeItem ec = value->element_count();

   // frequent special case: string
   //
   if (ec < 60 && is_plain_string(value))
      {
        text << var_name << "←\"";
        loop(e, ec)   text << value->get_char_value(e);
        text << "\"";
        PUSH_TEXT
        Workspace::pop_FC();   // restore ⎕FC
        return;
      }

const APL_types::Depth depth = value->compute_depth();
   // frequent special case: simple scalar or short simple vector
   //
   if (depth <= 1 && value->get_rank() <= 1 && ec < 20)   // short simple vector
      {
        text << var_name << "←";
        if (value->element_count())   // non-empty value
           {
             // a lone item (e.g. "V←5") parses back as a *scalar*, which
             // would silently turn a genuine 1-element vector into a
             // scalar. Force vector shape with a leading , (ravel) in
             // that case.
             //
             if (value->get_rank() == 1 && ec == 1)   text << ",";

             loop(e, value->element_count())
                 {
                   if (e)   text << " ";
                   Cell cache;
                   const Cell & cell = value->get_cravel(e, cache);
                   const UCS_string item_e = do_CR10_simple_cell(cell);
                   text << item_e;
                 }
           }
        else                         // empty vector
           {
             if (value->is_character_cell(0))   text << "''";
             else                                           text << "⍬";
           }
        PUSH_TEXT
        Workspace::pop_FC();   // restore ⎕FC
        return;
      }

   // VAR ← (depth+1)⍴0. The first depth items are used as temporary values
   // for the different depths, while the last item is for saving ⎕IO.
   //
   text << TMP_VAR(depth) "←⎕IO ◊ ⎕IO←0   ⍝ " << var_name << "←";    PUSH_TEXT

   do_CR10_level(result, 0, *value);
   text << "⎕IO←" TMP_VAR(depth) << " ◊ "
        << var_name << "←⍙¯_0_∆¯";                                   PUSH_TEXT
   text << "⊣⎕EX ⊃";
   loop(d, depth + 1)   text << " '" << TMP_VAR(d) << "'";
                                                                     PUSH_TEXT
   Workspace::pop_FC();   // restore ⎕FC
}
//════════════════════════════════════════════════════════════════════════════
const char *
Quad_CR::get_legend(FunctionGroup::Legend_type lt) const
{
   switch(lt)
      {
        default: return "";

        case LET_FUN_PREFIX: return
"   ┌─── Legend:───────────────────────────────────────────────────┐\n"
"   │    b - byte vector (vector of integers between -128 and 255) │\n"
"   │    h - hex string (characters 0-9 or A-F resp. a-f)          │\n"
"   │    i - integer vector                                        │\n"
"   │    l - string of (\\n-terminated) lines                       │\n"
"   │    m - character matrix                                      │\n"
"   │    n - nested vector of strings                              │\n"
"   │    r - base64 string according to RFC 4648                   │\n"
"   │    s - string                                                │\n"
"   │    t - token                                                 │\n"
"   │    v - T,V (integer tag T and byte vector V)                 │\n"
"   └──────────────────────────────────────────────────────────────┘\n"
"\n";

   case LET_MAP_SUFFIX: return
"\n"
"   if N ⎕CR has an inverse M ⎕CR then -N can be used instead of M.\n";
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::print_fun_syntax(ostream & out,
                          const function_info & info) const
{
   out << "    " << info.comment_fun << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::print_map_syntax(ostream & out,
                          const function_info & info) const
{
char NN[10];   SPRINTF(NN, "%2d", int(info.axis));
const char * name = info.function_name;
   out << "      " << NN << " ⎕CR  ←→"
       << UCS_string(24 - strlen(name), UNI_SPACE)
       << "'" << name << "' ⎕CR  ←→  ⎕CR." << name << endl;
}
//────────────────────────────────────────────────────────────────────────────
Token
Quad_CR::do_eval_B(cValue_R B, bool remove_extra_spaces)
{
UCS_string symbol_name(B);
   symbol_name.remove_trailing_whitespaces();

   /*  return an empty character matrix,     if:
    *  1) symbol_name is not known,          or
    *  2) symbol_name is not user defined,   or
    *  3) symbol_name is a function,         or
    *  4) symbol_name is not displayable
    */

   if (symbol_name.size() == 0)   return Token(TOK_APL_VALUE1, Str0_0(LOC));

const Function * function = 0;
   if (symbol_name[0] == UNI_MUE)   // macro
      {
        loop(m, Macro::MAC_COUNT)
            {
              const Macro * macro =
                    Macro::get_macro(Macro::Macro_num(m));
              if (symbol_name == macro->get_name())
                 {
                   function = macro;
                   break;
                 }
            }
      }
   else   // maybe defined function
      {
        const NamedObject * obj = Workspace::lookup_existing_name(symbol_name);
        if (obj && obj->is_user_defined())
           {
             function = obj->get_function();
             if (function && function->get_exec_properties()[0])   function = 0;
           }
      }
   if (function == 0)   return Token(TOK_APL_VALUE1, Str0_0(LOC));

   // show the function...
   //
const UCS_string ucs = function->canonical(false);
UCS_string_vector tlines;
   ucs.to_vector(tlines);
int max_len = 0;
   loop(row, tlines.size())
      {
        if (remove_extra_spaces)
           tlines[row].remove_leading_and_trailing_whitespaces();

        if (max_len < tlines[row].ssize())   max_len = tlines[row].ssize();
      }

Shape shape_Z;
   shape_Z.add_shape_item(tlines.size());
   shape_Z.add_shape_item(max_len);

Value_P Z(shape_Z, LOC);
   loop(row, tlines.size())
      {
        const UCS_string & line = tlines[row];
        loop(col, line.size())
            Z->next_ravel_Char(line[col]);

        loop(col, max_len - line.size())
            Z->next_ravel_Char(UNI_SPACE);
      }

   Z->check_value(LOC);
   return Token(TOK_APL_VALUE1, Z);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR5_6(int A_5_6, cValue_R B)
{
const char * alpha = (A_5_6 == 5) ? "0123456789ABCDEF" : "0123456789abcdef";
Shape shape_Z(B.get_shape());
   if (shape_Z.get_rank() == 0)   // scalar B
      {
        shape_Z.add_shape_item(2);
      }
   else
      {
        shape_Z.set_shape_item(B.get_rank() - 1, B.get_cols()*2);
      }

Value_P Z(shape_Z, LOC);

   loop(b, B.element_count())
       {
         const int val = B.get_byte_value(b) & 0x00FF;
         const int h = alpha[val >> 4];
         const int l = alpha[val & 0x0F];
         Z->next_ravel_Char(Unicode(h));
         Z->next_ravel_Char(Unicode(l));
       }

   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR10(cValue_R B)
{
   // cannot use PrintBuffer here because the lines in ucs_vec
   // have different lengths

   // collect the APL code that produces B in ucs_vec
   //
UCS_string_vector ucs_vec;
   do_CR10(ucs_vec, &B);

Value_P Z(ucs_vec.size(), LOC);
   loop(line, ucs_vec.size())
      {
         Value_P Z_line(ucs_vec[line], LOC);
         Z->next_ravel_Pointer(Z_line.get());
      }

   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::do_CR10(UCS_string_vector & result, const cValue * B)
{
   // B is the name of a variable or function.
   // result shall be the APL code that produces it.
   //
const UCS_string symbol_name(*B);
const Symbol * symbol = Workspace::lookup_existing_symbol(symbol_name);
   if (symbol == 0)
      {
        MORE_ERROR() << "10⎕CR: bad Symbol in do_CR10()";
        DOMAIN_ERROR;
      }

   switch(symbol->get_NC())
      {
        case NC_VARIABLE:
             {
               // keep the Value_P alive: some system variables (e.g. ⎕SYL)
               // compute a fresh value in get_apl_value().
               //
               const Value_P value = symbol->get_apl_value();
               do_CR10_variable(result, symbol_name, value.get());
               return;
             }

        case NC_FUNCTION:
        case NC_OPERATOR:
             {
               const Function & ufun = *symbol->get_function();

               // Bugs28 #92: 1⎕CR/2⎕CR/8⎕CR/9⎕CR/11⎕CR already suppress
               // a locked function's body (get_exec_properties()[0],
               // see the "function = 0" case above) and show only its
               // name -- do_CR10() had no such check at all, disclosing
               // the full body (with a ⍫ closer to mark it locked, but
               // the body was there regardless).
               //
               // the bare name is not an expression that produces the
               // function: DOMAIN ERROR like 2 ⎕TF (Bugs37 #74)
               //
               if (ufun.get_exec_properties()[0])
                  {
                    MORE_ERROR() << "10 ⎕CR: '" << symbol_name
                                 << "' is locked; its definition cannot be"
                                    " disclosed.";
                    DOMAIN_ERROR;
                  }

               const UCS_string text = ufun.canonical(false);
               if (ufun.is_lambda())
                  {
                    UCS_string res = symbol->get_name();
                    res << UNI_LEFT_ARROW << UNI_L_CURLY;
                    int t = 0;
                    while (t < text.ssize())   // skip λ header
                       {
                         const Unicode uni = text[t++];
                         if (uni == UNI_LF)   break;
                       }

                    UCS_string body;
                    while (t < text.ssize())   // copy body
                        {
                          const Unicode uni = text[t++];
                          if (uni == UNI_LF)   break;
                           body << uni;
                        }

                    // text (ufun.canonical()) already has the λ← that
                    // Executable::compute_lambda_body() synthesizes
                    // before the last statement baked in as ordinary
                    // source text (a lambda has no separate "original
                    // source" the way a ∇-function does). Emitting it
                    // unstripped meant the tokenizer synthesized a
                    // SECOND λ← over it on the next )LOAD/⎕FX, growing
                    // by one λ← on every )DUMP/)LOAD cycle. Find the
                    // same insertion point compute_lambda_body() used
                    // (after the last top-level ◊, or the very start if
                    // none) and strip it back out here, with the same
                    // (string- and brace-aware) ◊ scan. See Bugs27 #37.
                    //
                    const ShapeItem sols =
                          Executable::lambda_last_statement(body);  // Bugs40 #41
                    if (sols + 1 < body.ssize() &&
                        body[sols] == UNI_LAMBDA &&
                        body[sols + 1] == UNI_LEFT_ARROW)
                       {
                         body.erase(sols);   // erase() removes 1 char;
                         body.erase(sols);   // call twice for "λ←"
                       }

                    res << body;

                    // the local variables, like Symbol::dump() for )DUMP,
                    // e.g. R←{A←⍵ ◊ A×2;A} (Bugs41 #35)
                    //
                    if (const UserFunction * uf = ufun.get_func_ufun())
                       loop(l, uf->local_var_count())
                           res << ";" << uf->get_local_var(l)->get_name();

                    res << (UNI_R_CURLY);
                    result.push_back(res);
                  }
               else
                  {
                    UCS_string res(UNI_NABLA);

                    loop(u, text.ssize())
                       {
                         if (text[u] == '\n')
                             {
                               result.push_back(res);
                               res.clear();
                               UCS_string next(text, u+1, text.size()-(u+1));
                               if (!next.is_comment_or_label() &&
                                   u < (text.ssize() - 1))   res << UNI_SPACE;
                             }
                         else
                             {
                               res << text[u];
                             }
                       }
                    res << (ufun.get_exec_properties()[0]
                         ? UNI_DEL_TILDE : UNI_NABLA);
                    result.push_back(res);
                  }
               return;
             }

        default: MORE_ERROR() << "⎕RVAL: bad symbol->get_NC() in do_CR10()";
                 DOMAIN_ERROR;
      }
}
//════════════════════════════════════════════════════════════════════════════
const char *
Quad_CR::do_CR10_structured(UCS_string_vector & result,
                            const UCS_string & var_name,
                            const cValue * value)
{
   if (value->get_rank() != 2)   return "bad rank (structured variable)";
   if (value->get_cols() != 2)   return "bad shape (structured variable)";

   // the members in the order of their names (for readability)
   //
std::vector<ShapeItem> rows;
   if (value->is_structured())   value->used_members(rows, true);
   else   loop(r, value->get_rows())   rows.push_back(r);

   for (size_t rr = 0; rr < rows.size(); ++rr)
       {
         const ShapeItem r = rows[rr];
         Cell cache_m;
         const Cell & member_cell = value->get_cravel(2*r, cache_m);
         Value_P member_name_v = member_cell.try_pointer_value();
         if (!member_name_v)   continue;
         const cValue * member_name = member_name_v.get();

         // unused member entries are integer 0.
         //
         if (!member_name->is_char_string())   continue;

         const UCS_string member_ucs(*member_name);
         UCS_string member_path = var_name;
         member_path << UNI_FULLSTOP << member_ucs;

         Cell cache_d;
         const Cell & data_cell = value->get_cravel(2*r + 1, cache_d);
         if (data_cell.is_simple_cell())
            {
              member_path << UNI_LEFT_ARROW;
              const UCS_string data_value = do_CR10_simple_cell(data_cell);
              member_path << data_value;
              result.push_back(member_path);
            }
         else
            {
              // a nested (but not structured) member value, e.g. a nested
              // vector of strings: as one line NAME.member←value (2 ⎕TF)
              // if possible, which is more readable than the general 10 ⎕CR
              // form (with temporary variables) of nested values.
              //
              const cValue * sub = data_cell.get_pointer_value().get();
              if (!sub->is_member())
                 {
                   const Token tok = Quad_TF::tf2_var(member_path, *sub);
                   if (tok.get_Class() == TC_VALUE &&
                       tok.get_apl_val()->is_char_string() &&
                       tok.get_apl_val()->element_count())
                      {
                        result.push_back(UCS_string(*tok.get_apl_val()));
                        continue;
                      }
                 }
              do_CR10_variable(result, member_path, sub);
            }
       }

   return 0;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::do_CR10_level(UCS_string_vector & result, size_t level,
                       const cValue & value)
{
UCS_string text;
UCS_string indent(2*(level + 1), UNI_SPACE);
UCS_string var_level;   var_level << TMP_VAR(level); 
UCS_string ind_var_level = indent;   ind_var_level << var_level;

   text << ind_var_level << "←";

   // important special case: string
   //
   if (value.element_count() < int(60 - 2*level) && is_plain_string(&value))
      {
        text << "\"";
        loop(e, value.element_count())
            text << value.get_char_value(e);
        text << "\"";                                                PUSH_TEXT
        return;
      }

   text << value.nz_element_count()
        << "⍴0   ⍝ L" << int(level) << " zeroes";                         PUSH_TEXT

int nested_count = 0;
int simple_count = 0;
int zero_count  = 0;
   loop(v, value.nz_element_count())
       {
         Cell cache;
         const Cell & cell = value.get_cravel(v, cache);
         if (cell.is_pointer_cell())
            {
              ++nested_count;
              continue;
            }
         // exactly 0 (the ⍴0 fill), not near 0: 1E¯11 is a value of its
         // own (Bugs40 #36)
         //
         if (cell.is_numeric() && cell.get_real_value() == 0.0 &&
             (!cell.is_complex_cell() || cell.get_imag_value() == 0.0))
            {
              ++zero_count;
            }
         else
            {
              ++simple_count;
            }
       }

   if (simple_count)
      {
        // if all items of value are numeric, then we can safely use ' '.
        // as item separator. Otherwise we need commas (which is less
        // efficient)
        //
        text << indent << "⍝ L" << int(level) << ": ";
        if (zero_count)   text << zero_count << "+";
        text << simple_count << " simple item(s)...";                PUSH_TEXT
        const ShapeItem ec = value.nz_element_count();
        for (ShapeItem e = 0; e < ec;)
            {
              Cell cache;
              const Cell & cell = value.get_cravel(e, cache);
              if (cell.is_pointer_cell())
                 {
                   ++e;
                   continue;
                 }

              UCS_string U1;   // ((⊃V    (fixed size)
              UCS_string U2;   // indices (variable size)
              UCS_string U3;   // ])←     (fixed size)
              UCS_string U4;   // items   (variable size)

              // code for one item
              //
              U1 << var_level << "[";
              U2 << e;
              U3 << "]←";
              U4 << do_CR10_simple_cell(cell);
              ++e;

              UCS_string item_text;
              item_text << U1 << U2 << U3 << U4;

             const int line_limit = 72 - indent.size() - U1.size() - U3.size();

             // fill U2 and U4 with more items until line_limit is reached...
             //
             bool has_string = false;
             int count = 1;        // from first item above
             int e_from = e - 1;   // dito.
             while (e < ec && (U2.ssize() + U4.ssize()) < line_limit)
                   {
                     const ShapeItem e0 = e++;
                     Cell cache2;
                     const Cell & cell = value.get_cravel(e0, cache2);
                     if (cell.is_pointer_cell())   continue;

                     U2 << " " << e - 1;   // - 1 since e++ above
                     ++count;
                     const UCS_string text_e = do_CR10_simple_cell(cell);
                     if (U4.back() == UNI_SINGLE_QUOTE &&
                         text_e.front() == UNI_SINGLE_QUOTE)
                        {
                          U4.pop_back();   // trailing '
                          U4 << UCS_string(text_e, 1, text_e.size() - 1);
                          has_string = true;
                        }
                     else
                        {
                          U4 << Invalid_Unicode << text_e;   // for now
                        }
                   }

              // now we know if we need commas instead of spaces
              //
              loop(u, U4.size())
                  {
                    if (U4[u] == Invalid_Unicode)
                       U4[u] = has_string ? UNI_COMMA : UNI_SPACE;
                  }

              if (count > 3 && count == (e - e_from))   // consecutive indices
                 {
                   U2.clear();
                   U2 << e_from << "+⍳" << count;
                 }

              text << indent << U1 << U2 << U3 << U4;                PUSH_TEXT
            }
      }

   if (nested_count)
      {
        text << indent << "⍝ L" << int(level) << ": " << nested_count
             << " nested item(s)...";                                PUSH_TEXT
        loop(v, value.nz_element_count())
            {
              if (!value.is_pointer_cell(v))   continue;
              const cValue & sub_val = *value.get_pointer_value(v);
              do_CR10_level(result, level + 1, sub_val);

              // a structured value (e.g. an item S of V←S T) is written
              // as its member table (an N×2 matrix), which 38 ⎕CR makes
              // structured again. Its members that are structured values
              // are items of the table and therefore handled the same way.
              //
              text << indent << var_level << "[" << v << "]←⊂";
              if (sub_val.is_member())   text << "38 ⎕CR ";
              text << TMP_VAR(level + 1);                            PUSH_TEXT
            }
      }

   // final reshape
   //
const Shape & shape = value.get_shape();
   if (shape.get_rank() != 1 || shape.get_volume() == 0)
      {
        text << ind_var_level << "←" <<  do_CR10_shape(shape)
             << "⍴" << var_level
             << "   ⍝ L" << int(level) << " final reshape";          PUSH_TEXT
      }
   else
      {
        text << indent << "⍝ no (need for) L" << int(level)
             << " final reshape";                                    PUSH_TEXT
      }
}
//────────────────────────────────────────────────────────────────────────────
UCS_string
Quad_CR::do_CR10_simple_cell(const Cell & cell)
{
UCS_string text;
   if (cell.is_character_cell())
      {
        // be careful with non-printable characters and quotes
        //
        const Unicode uni = cell.get_char_value();
        if (uni == UNI_SINGLE_QUOTE)   return text << "''''";

        // Tokenizer::tokenize_string1() treats U+2018/U+2019 ('smart
        // quotes') as equivalent to the ASCII quote when scanning for an
        // escaped '' pair inside a '...' string, but always reconstructs
        // that escape as plain U+0027 — so a literal U+2018/U+2019 can
        // never round-trip through a '...' string at all (unlike U+0027,
        // which the doubling above does handle). Fall back to (⎕UCS n)
        // for those, same as for other characters that don't fit '...'.
        //
        // also a character that UTF-8 cannot encode, e.g. a surrogate
        // code point, which )LOAD would decode differently (Bugs38 #41)
        //
        if (uni < ' ' || uni == 127 || Avec::is_single_quote(uni) ||
            !is_UTF8_encodable(uni))
           {
             return text << "(⎕UCS " << int(uni) << UNI_R_PARENT;
           }
        return text << "'" << uni << "'";
      }

   if (cell.is_integer_cell())   return text << cell.get_int_value();
   if (cell.is_real_cell())      return do_CR10_double(cell.get_real_value());
   if (cell.is_complex_cell()) return do_CR10_double(cell.get_real_value())
                                    << UNI_J
                                    << do_CR10_double(cell.get_imag_value());
   FIXME;   // cell is not simple
}
//────────────────────────────────────────────────────────────────────────────
UCS_string
Quad_CR::do_CR10_double(double num)
{
   // 10 ⎕CR must reconstruct the exact value of num, therefore (unlike
   // UCS_string::operator <<(double), which trims 'near-int' values to
   // 2 significant digits for compact display) we never trade away
   // precision. We do, however, use the shortest of %.15g/%.16g/%.17g
   // that still round-trips exactly, so that 'nice' values like 3.1415
   // are not needlessly spelled out to full (17 digit) double precision.
   //
char cc[40];
   for (int prec = 15; prec <= 17; ++prec)
       {
         SPRINTF(cc, "%.*g", prec, num);
         if (strtod(cc, 0) == num)   break;
       }

UCS_string result;
   loop(c, sizeof(cc))
       {
         const char digit = cc[c];
         if (digit == 0)           break;
         if (digit == 'e')         result << UNI_E;
         else if (digit == '-')    result << UNI_OVERBAR;
         else if (digit == '+')    ;   // APL exponents have no '+' sign
         else                      result << Unicode(digit);
       }

   return result;
}
//────────────────────────────────────────────────────────────────────────────
UCS_string
Quad_CR::do_CR10_shape(const Shape & shape)
{
   if (shape.get_rank() == 0)   return UCS_string(UNI_ZILDE);   // scalar

UCS_string result;
   loop(r, shape.get_rank())
       {
         if (r)   result << UNI_SPACE;
         result << shape.get_shape_item(r);
       }
   return result;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR14(cValue_R B)
{
const char * hex = "0123456789abcdef";
CDR_string cdr;
   CDR::to_CDR(cdr, &B);

const ShapeItem len = cdr.size();
Value_P Z(2*len, LOC);
   loop(l, len)
       {
         const Unicode uh = Unicode(hex[0x0F & cdr[l] >> 4]);
         const Unicode ul = Unicode(hex[0x0F & cdr[l]]);
         Z->next_ravel_Char(uh);
         Z->next_ravel_Char(ul);
       }
   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR15(cValue_R B)
{
   if (B.get_rank() > 1)   RANK_ERROR;

   // an odd length is a LENGTH ERROR, like for 13 ⎕CR (Bugs37 #73)
   //
   if (B.element_count() & 1)   LENGTH_ERROR;

CDR_string cdr;
const ShapeItem len = B.element_count()/2;
ShapeItem bI = 0;
   loop(b, len)
       {
         const int n1 = nibble(B.get_char_value(bI++));
         const int n2 = nibble(B.get_char_value(bI++));
         if (n1 < 0 || n2 < 0)   DOMAIN_ERROR;
         cdr.push_back(16*n1 + n2);
       }

   Value_P Z = CDR::from_CDR(cdr, LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR16(cValue_R B)
{
   if (B.get_rank() > 1)   RANK_ERROR;

const ShapeItem full_quantums = B.element_count() / 3;
const ShapeItem len_Z = 4 * ((B.element_count() + 2) / 3);
Value_P Z(len_Z, LOC);

const char *alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                    "abcdefghijklmnopqrstuvwxyz"
                    "0123456789+/";

ShapeItem bI = 0;
   loop(b, full_quantums)   // encode full quantums
      {
        /*      -- b1 -- -- b2 -- -- b3 --
             z: 11111122 22223333 33444444
         */
        const int b1 = B.get_char_value(bI++) & 0x00FF;
        const int b2 = B.get_char_value(bI++) & 0x00FF;
        const int b3 = B.get_char_value(bI++) & 0x00FF;

        const int z1 = b1 >> 2;
        const int z2 = (b1 & 0x03) << 4 | (b2 & 0xF0) >> 4;
        const int z3 = (b2 & 0x0F) << 2 | (b3 & 0xC0) >> 6;
        const int z4 =  b3 & 0x3F;

        Z->next_ravel_Char(Unicode(alpha[z1]));
        Z->next_ravel_Char(Unicode(alpha[z2]));
        Z->next_ravel_Char(Unicode(alpha[z3]));
        Z->next_ravel_Char(Unicode(alpha[z4]));
      }

   // process final bytes
   //
   switch(B.element_count() - 3*full_quantums)
      {
        case 0: break;   // length of B is 3 * N

        case 1:          //  length of B is 3 * N + 1
                {
                  const int b1 = B.get_char_value(bI++) & 0x00FF;
                  const int b2 = 0;

                  const int z1 = b1 >> 2;
                  const int z2 = (b1 & 0x03) << 4 | (b2 & 0xF0) >> 4;

                  Z->next_ravel_Char(Unicode(alpha[z1]));
                  Z->next_ravel_Char(Unicode(alpha[z2]));
                  Z->next_ravel_Char(Unicode('='));
                  Z->next_ravel_Char(Unicode('='));
                }
                break;

        case 2:          // two bytes remaining
                {
                  const int b1 = B.get_char_value(bI++) & 0x00FF;
                  const int b2 = B.get_char_value(bI++) & 0x00FF;
                  const int b3 = 0;

                  const int z1 = b1 >> 2;
                  const int z2 = (b1 & 0x03) << 4 | (b2 & 0xF0) >> 4;
                  const int z3 = (b2 & 0x0F) << 2 | (b3 & 0xC0) >> 6;

                  Z->next_ravel_Char(Unicode(alpha[z1]));
                  Z->next_ravel_Char(Unicode(alpha[z2]));
                  Z->next_ravel_Char(Unicode(alpha[z3]));
                  Z->next_ravel_Char(Unicode('='));
                }
                break;
      }

   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR17(cValue_R B)
{
   if (B.get_rank() != 1)   RANK_ERROR;

const int cols = B.get_cols();
   if (cols == 0)   return Str0(LOC);  // empty value
   if (cols & 3)    LENGTH_ERROR;      // length not 4*n

   // figure number of missing chars in final quantum. Check cols-1 (the
   // true last character) first: a lone '=' at cols-2 with a non-'=' at
   // cols-1 (e.g. "AA=A") is not padding at all, just a stray '=' in the
   // last quantum's 3rd position -- checking cols-2 first (as before)
   // mistook it for 2 missing bytes and silently derived the wrong
   // length (Blake McBride, Bugs12.md #8). The loop below rejects that
   // case explicitly once missing is (correctly) 0 here.
   //
int missing = 0;
   if (B.get_char_value(cols - 1) == '=')
      {
        missing = 1;
        if (B.get_char_value(cols - 2) == '=')   missing = 2;
      }

const ShapeItem len_Z = 3 * (B.element_count() / 4) - missing;
const ShapeItem quantums = B.element_count() / 4;

Value_P Z(len_Z, LOC);
ShapeItem bI = 0;
   loop(q, quantums)
       {
         const int b1 = sixbit(B.get_char_value(bI++));
         const int b2 = sixbit(B.get_char_value(bI++));
         const int q3 = sixbit(B.get_char_value(bI++));
         const int q4 = sixbit(B.get_char_value(bI++));
         const int b3 = q3 & 0x3F;
         const int b4 = q4 & 0x3F;

         /*    b1       b2       b3       b4
            --zzzzzz --zzzzzz --zzzzzz --zzzzzz
              111111   112222   223333   333333
          */
         const int z1 =  b1 << 2         | (b2 & 0x30) >> 4;
         const int z2 = (b2 & 0x0F) << 4 | b3 >> 2;
         const int z3 = (b3 & 0x03) << 6 | b4;

         if (b1 < 0 || b2 < 0 || q3  == -1 || q4 == -1)   DOMAIN_ERROR;

         // '=' (sixbit() == 64, RFC 4648's pad character) is only valid
         // as one or both of the last quantum's trailing characters
         // (checked against 'missing' above, which was itself derived
         // from those same trailing characters); anywhere else -- b1/b2
         // of any quantum, or q3/q4 of a non-last quantum, or q3/q4 of
         // the last quantum in excess of what 'missing' says -- it is a
         // malformed encoding, not valid padding (Bugs12.md #8).
         //
         if (b1 == 64 || b2 == 64)   DOMAIN_ERROR;
         if (q < (quantums - 1))
            {
              if (q3 == 64 || q4 == 64)   DOMAIN_ERROR;
            }
         else
            {
              if (missing == 0 && (q3 == 64 || q4 == 64))   DOMAIN_ERROR;
              if (missing == 1 && q3 == 64)                 DOMAIN_ERROR;
            }

         if (q < (quantums - 1) || missing == 0)
            {
              Z->next_ravel_Char(Unicode(z1));
              Z->next_ravel_Char(Unicode(z2));
              Z->next_ravel_Char(Unicode(z3));
            }
         else if (missing == 1)   // k6 k2l4 l20000 =
            {
              Z->next_ravel_Char(Unicode(z1));
              Z->next_ravel_Char(Unicode(z2));
            }
         else                     // k6 k20000 = =
            {
              Z->next_ravel_Char(Unicode(z1));
            }
       }

   Z->set_proto_Spc();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR18(cValue_R B)
{
UCS_string ucs(B);
UTF8_string utf(ucs);
const ShapeItem length = utf.size();
Value_P Z(length, LOC);

   loop(l, length)   Z->next_ravel_Int(utf[l] & 0xFF);
   Z->set_proto_Int();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR19(cValue_R B)
{
   if (B.get_rank() > 1)   RANK_ERROR;
const ShapeItem len_B = B.element_count();

   // len_B is user-controlled and can be huge, so the byte buffer is
   // heap-allocated (not ALLOCA()'d on the stack).
   //
std::vector<UTF8> bytes_utf_vec(len_B + 10);
UTF8 * bytes_utf = bytes_utf_vec.data();
   loop(b, len_B)   bytes_utf[b] = B.get_byte_value(b);
   bytes_utf[len_B] = 0;

const UTF8_string utf(bytes_utf, len_B);
const UCS_string ucs(utf);
Value_P Z(ucs, LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR26(cValue_R B)
{
const ShapeItem len = B.element_count();
Value_P Z(B.get_shape(), LOC);
   loop(l, len)
      {
        if (Value_P v = B.try_pointer_value(l))
           {
             Value_P Z_sub = do_CR26(*v);
             Z->next_ravel_Pointer(Z_sub.get());
           }
        else
           {
             Z->next_ravel_Int(B.get_cell_type(l));
           }
      }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR27_28(int A_27_28, cValue_R B)
{
const ShapeItem len = B.element_count();
Value_P Z(B.get_shape(), LOC);

   if (A_27_28 == 28)
      {
        // 28 ⎕CR B: secondary value of each Cell (imaginary part for complex,
        // denominator for rational, 0 for all other types incl. packed int/char).
        loop(z, len)
            {
              Cell cache;
              const Cell & cB = B.get_cravel(z, cache);
              APL_Integer data = 0;
              if (Value_P v = cB.try_pointer_value())
                 {
                   Value_P Z_sub = do_CR27_28(28, *v);
                   Z->next_ravel_Pointer(Z_sub.get());
                   continue;
                 }
              if (cB.get_cell_type() == CT_COMPLEX)
                 memcpy(&data, cB.get_u1(), sizeof(data));
              else if (cB.get_cell_type() == CT_CELLREF)
                 {
                   data = APL_Integer(cB.get_cell_owner());
                 }
#ifdef cfg_RATIONAL_NUMBERS_WANTED
              // get_denominator() (FloatCell's own, real implementation
              // under cfg_RATIONAL_NUMBERS_WANTED -- see FloatCell.hh):
              // a rational value is encoded as a FloatCell variant (a
              // union of a plain double vs. a numerator/denominator
              // pair, distinguished by denominator != 0), not a separate
              // cell type -- there is no third numeric cell type to
              // check for here. The previous code instead memcpy'd
              // FloatCell's raw union bits unconditionally (giving
              // nonsense for an ordinary, non-rational FloatCell, whose
              // union holds a plain double, not a numerator) and gave a
              // bare "data = 1" for EVERY IntCell regardless of value --
              // IntCell never represents a rational at all, so it must
              // always report 0 here like every other non-rational,
              // non-complex type already correctly does (see this
              // function's own doc comment above: "0 for all other
              // types incl. packed int/char"). Reproduced live: Bill
              // Heagy, 28⎕CR of a plain int/nested-int B wrongly showed
              // 1 (or a memcpy'd double reinterpreted as an int) for
              // every numeric item instead of 0, but only in a build
              // configured with RATIONAL_NUMBERS_WANTED=yes.
              //
              else if (cB.get_cell_type() == CT_FLOAT)
                 data = cB.get_denominator();
#endif
              Z->next_ravel_Int(data);
            }
        Z->check_value(LOC);
        return Z;
      }

   // 27 ⎕CR B: primary value of each item.
   // For packed ravels, read directly from packed storage (bypasses Cell fetchers).
   switch (B.get_ravel_type())
      {
        case RPT_INT64:
           { const int64_t * pB = B.cravel_int64();
             loop(z, len)   Z->next_ravel_Int(pB[z]);
             Z->check_value(LOC);
             return Z;
           }

        case RPT_FLOAT64:
           { const double * pB = B.cravel_float64();
             loop(z, len)
                 {
                   APL_Integer bits = 0;
                   memcpy(&bits, pB + z, sizeof(bits));
                   Z->next_ravel_Int(bits);
                 }
             Z->check_value(LOC);
             return Z;
           }

        case RPT_COMPLEX:
           { const double * pB = B.cravel_complex();   // re0 im0 re1 im1 ...
             loop(z, len)
                 {
                   APL_Integer bits = 0;
                   memcpy(&bits, pB + 2*z, sizeof(bits));   // real part
                   Z->next_ravel_Int(bits);
                 }
             Z->check_value(LOC);
             return Z;
           }

        case RPT_BOOL:
           { const uint64_t * pB = B.cravel_bool();
             loop(z, len)
                 Z->next_ravel_Int((pB[z >> 6] >> (z & 63)) & 1);
             Z->check_value(LOC);
             return Z;
           }

        case RPT_UNICODE16:
           { const uint16_t * pB = B.cravel_unicode16();
             loop(z, len)   Z->next_ravel_Int(pB[z]);
             Z->check_value(LOC);
             return Z;
           }

        case RPT_UNICODE32:
           { const Unicode * pB = B.cravel_unicode32();
             loop(z, len)   Z->next_ravel_Int(pB[z]);
             Z->check_value(LOC);
             return Z;
           }

        default:   // RPT_CELLS: use the Cell-by-Cell path
           break;
      }

   loop(z, len)
       {
         Cell cache;
         const Cell & cB = B.get_cravel(z, cache);
         if (Value_P v = cB.try_pointer_value())
            {
              Value_P Z_sub = do_CR27_28(27, *v);
              Z->next_ravel_Pointer(Z_sub.get());
            }
         else
            {
              APL_Integer data = 0;
              if (cB.get_cell_type() == CT_CHAR)
                 data = cB.get_char_value();
              else if (cB.get_cell_type() == CT_CELLREF)
                 data = APL_Integer(cB.get_lval_value());
              else
                 memcpy(&data, cB.get_u0(), sizeof(data));
              Z->next_ravel_Int(data);
            }
       }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR48(cValue_R B)
{
   return IntScalar(B.get_ravel_type(), LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR49(cValue_R B)
{
   // the *effective* threshold, which ⎕SYL[34;2] and --pack_min can
   // change at runtime -- not the compile-time default
   // Value::PACKED_MINIMUM_LENGHT that it is merely initialised from
   // (Blake McBride, Bugs24 #4).
   return IntScalar(Quad_SYL::pack_min_length, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::hex_of_int_cell(int A_50_51, const Cell & cB, const char * idx_txt)
{
   // is_near_int() alone is not enough: ComplexCell::is_near_int() checks
   // that the real *and* imaginary parts are each individually integral,
   // which is true (and misleading) for e.g. ¯1J1 -- both -1 and 1 are
   // "near an int", but ¯1J1 is not a real integer. Reject complex cells
   // outright.
   if (cB.is_complex_cell() || !cB.is_near_int())
      {
        MORE_ERROR() << "50/51 ⎕CR B : B" << idx_txt
                     << " is not an integer";
        DOMAIN_ERROR;
      }

const APL_Integer value = cB.get_near_int();
const char * format = (A_50_51 == 50) ? "%0*llX" : "%0*llx";
char cc[24];

   if (value >= 0)
      {
        // no leading zeros -- except for 0 itself, which %llX/%llx
        // already renders as "0" rather than an empty string.
        SPRINTF(cc, (A_50_51 == 50) ? "%llX" : "%llx", ulong_long(value));
      }
   else
      {
        // negative: two's complement, using the fewest whole BYTES (not
        // just nibbles) that both represent the value correctly and keep
        // the top bit set (so it reads as negative); byte-alignment is
        // what guarantees an even digit count, and the digits *above*
        // the value's own minimal width come out as 'F' automatically,
        // since two's-complement sign-extension of a negative number is
        // all-1-bits. E.g. ¯1 → FF (1 byte; -1 alone would need just one
        // nibble, 0xF, but that is not byte-aligned, so it widens to
        // 0xFF), ¯200 → FF38 (2 bytes; -200 does not fit in 1 signed
        // byte).
        //
        int nbytes = 1;
        for (; nbytes < 8; ++nbytes)
           {
             const int64_t half = int64_t(1) << (8*nbytes - 1);
             if (value >= -half && value <= half - 1)   break;
           }

        const uint64_t mask = (nbytes == 8) ? ~0ULL
                                            : (1ULL << (8*nbytes)) - 1;
        const uint64_t bits = uint64_t(value) & mask;
        SPRINTF(cc, format, 2*nbytes, ulong_long(bits));
      }

   return Value_P(UCS_ASCII_string(cc), LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR50_51(int A_50_51, cValue_R B)
{
   // elementwise (rather than 5/6's whole-vector) integer → hex string.
   // A scalar B converts to a plain (non-nested) string; a non-scalar B
   // converts to a same-shaped Z with one nested hex string Z[IDX] per
   // B[IDX] (recursing into nested items of B the same way do_CR26()
   // does, and applying the same scalar-B-is-a-plain-string rule at
   // every recursion level).
   //
   if (B.is_scalar())
      {
        Cell cache;
        return hex_of_int_cell(A_50_51, B.get_cscalar(cache), "");
      }

Value_P Z(B.get_shape(), LOC);

   loop(b, B.element_count())
       {
         Cell cache;
         const Cell & cB = B.get_cravel(b, cache);
         if (Value_P v = cB.try_pointer_value())
            {
              Value_P Z_sub = do_CR50_51(A_50_51, *v);
              Z->next_ravel_Pointer(Z_sub.get());
              continue;
            }

         char idx_txt[24];   // "[" + up to 20 digits/sign (int64) + "]" + NUL
         SPRINTF(idx_txt, "[%lld]", long_long(b));
         Value_P Z_sub = hex_of_int_cell(A_50_51, cB, idx_txt);
         Z->next_ravel_Pointer(Z_sub.get());
       }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
uint32_t
Quad_CR::crc32_of(cValue_R B)
{
   if (B.get_rank() > 1)   RANK_ERROR;

const ShapeItem len_B = B.element_count();

uint32_t crc = 0xFFFFFFFFU;
   loop(b, len_B)
       // B.get_byte_value(b) throws DOMAIN ERROR if B[b] is not a byte
       // (integer in [-128, 255], same convention as do_CR33()/do_CR34())
       crc = apl_crc::crc32_update(crc, uint8_t(B.get_byte_value(b)));

   return crc ^ 0xFFFFFFFFU;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR52(cValue_R B)
{
   return IntScalar(APL_Integer(crc32_of(B)), LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR53(cValue_R B)
{
const uint32_t crc = crc32_of(B);

char cc[9];
   SPRINTF(cc, "%8.8X", crc);

Value_P Z(8, LOC);
   loop(z, 8)   Z->next_ravel_Char(Unicode(cc[z]));
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR30(cValue_R B)
{
   // Z is B with all items conformed to the same rank and shape. Primarily
   // an internal function used in macros Z__LO_RANK_X5_B and Z__A_LO_RANK_X7_B
   // but possibly useful elsewhere.

const ShapeItem len_B = B.element_count();
   if (len_B == 0)   return CLONE(&B, LOC);

   // we use 'ShapeItem max_shape[MAX_RANK] max_shape' instead of
   // 'Shape max_shape' to avoid multiple recompute_volume() in class Shape
   // while looping along the B ravel.
   //
ShapeItem max_shape[MAX_RANK];
   loop(r, MAX_RANK)   max_shape[r] = 0;
sRank max_rank = 0;

   loop(b, len_B)
      {
        if (B.is_lval_cell(b))   DOMAIN_ERROR;
        if (!B.is_pointer_cell(b))   continue;   // simple scalar

        // the items are expanded to max_rank by prepending 1s (see below),
        // so their shapes are aligned on the trailing axes: max_shape[t]
        // is the maximum of the t'th axis counted from the END. Bugs37 #13.
        //
        const Shape sh = B.get_pointer_value(b)->get_shape();
        const sRank rk = sh.get_rank();
        if (max_rank < rk)   max_rank = rk;
        loop(t, rk)
           {
             const ShapeItem sh_t = sh.get_shape_item(rk - 1 - t);
             if (max_shape[t] < sh_t) max_shape[t] = sh_t;
           }
      }

Shape conformed;
   loop(r, max_rank)   conformed.add_shape_item(max_shape[max_rank - 1 - r]);
const ShapeItem conformed_len = conformed.get_volume();

Shape shape_Z(B.get_shape() + conformed);
Value_P Z(shape_Z, LOC);

   loop(b, len_B)
      {
        Cell cache;
        const Cell & cB = B.get_cravel(b, cache);
        if (Value_P v = cB.try_pointer_value())
           {
             // v may be shared with other values (variables, constants
             // in defined functions, structured variables), so the rank
             // must be expanded in a real copy (CLONE_P() under NEW_CLONE
             // is not one).
             //
             Value_P B_sub = v;
             if (v->get_rank() < conformed.get_rank())
                {
                  B_sub = v->clone(LOC);
                  Shape sh_sub = B_sub->get_shape();
                  sh_sub.expand_rank(conformed.get_rank());
                  B_sub->set_shape(sh_sub);
                }

             Value_P ZZ = Bif_F12_TAKE::do_take(conformed, *B_sub, false);
             loop(zz, conformed_len)
                 {
                   Cell cache_zz;
                   Z->next_ravel_Cell(ZZ->get_cravel(zz, cache_zz));
                 }
           }
        else if (conformed_len)   // simple scalar, and Z has room for it:
           {                      // conformed_len can be 0 when B mixes
                                   // an empty item with a scalar one (the
                                   // conformed shape is then the empty
                                   // item's), in which case Z has no
                                   // cells at all for this b -- writing
                                   // one unconditionally overflows Z's
                                   // allocation by one cell.
             // pad with the fill of the cell, e.g. ' ' for a character,
             // like ⊃ does (Bugs38 #29)
             Z->next_ravel_Cell(cB);
             loop(zz, (conformed_len - 1))   Z->next_ravel_Proto(cB);
           }
      }

   // an empty Z gets the prototype of the first item of B, like ⊃ (e.g. ' '
   // for (⍕⍤1)2 0⍴0, Bugs39 #85)
   //
   if (Z->is_empty() && len_B)
      {
        Cell cache;
        const Cell & cB0 = B.get_cfirst(cache);
        if (Value_P v = cB0.try_pointer_value())   Z->set_default(*v, LOC);
        else                                       Z->set_default(cB0, LOC);
      }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR31_32(int A_31_32, cValue_R B)
{
const ShapeItem len = B.element_count();
   if (len == 0)   LENGTH_ERROR;

Value_P Z(len, LOC);

PrintContext pctx = Workspace::get_PrintContext(PR_APL);
   pctx.set_style(PrintStyle(pctx.get_style() | PST_NO_FRACT_0));

   loop(b, len)
      {
        const cValue & row = *B.get_pointer_value(b);

        if (row.element_count() == 1)   // single item
           {
             Value_P Zrow = CLONE_P(row.get_pointer_value(0), LOC);
             Z->next_ravel_Pointer(Zrow.get());
             continue;
           }

        PrintBuffer pb;
        loop(col, row.element_count())
            {
              const cValue & item = *row.get_pointer_value(col);
              PrintBuffer pb_item(item, pctx, 0);
              pb.pad_height(UNI_SPACE, pb_item.get_row_count());
              if (A_31_32 == 31)   // align bottoms
                 pb_item.pad_height_above(UNI_SPACE, pb.get_row_count());
              else
                 pb_item.pad_height(UNI_SPACE, pb.get_row_count());
              pb.add_column(UNI_SPACE, 0, pb_item);
            }
        if (pb.get_row_count() == 1)
           {
             Value_P Zrow(pb.l1(), LOC);
             Z->next_ravel_Pointer(Zrow.get());
           }
        else
           {
             Value_P Zrow(pb, LOC);
             Z->next_ravel_Pointer(Zrow.get());
           }
      }

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_CR::do_CR33(cValue_R B)
{
   // convert B = Integer Tag, len bytes Data
   // to      Z = 4-byte Tag, 4-byte Len, len bytes Data
   //
   if (B.get_rank() > 1)   RANK_ERROR;
const ShapeItem len_B = B.element_count();
   if (len_B < 1)   LENGTH_ERROR;
const ShapeItem len_B1 = len_B - 1;
   if (!B.is_integer_cell(0))   DOMAIN_ERROR;
   loop (b,  len_B1)   B.get_byte_value(b + 1);   // DOMAIN ERROR if not byte

Value_P Z(len_B + 7, LOC);
const APL_Integer tag = B.get_int_value(0);
   // the TLV header has 4 bytes, decoded as int32_t by 34 ⎕CR (Bugs37 #50)
   if (tag != int32_t(tag))
      {
        MORE_ERROR() << "33 ⎕CR B: the tag B[1] does not fit into the"
                        " 4-byte (signed) tag of the TLV header";
        DOMAIN_ERROR;
      }
    Z->next_ravel_Char(Unicode(tag >> 24 & 0xFF));
    Z->next_ravel_Char(Unicode(tag >> 16 & 0xFF));
    Z->next_ravel_Char(Unicode(tag >>  8 & 0xFF));
    Z->next_ravel_Char(Unicode(tag       & 0xFF));
    Z->next_ravel_Char(Unicode(len_B1 >> 24 & 0xFF));
    Z->next_ravel_Char(Unicode(len_B1 >> 16 & 0xFF));
    Z->next_ravel_Char(Unicode(len_B1 >>  8 & 0xFF));
    Z->next_ravel_Char(Unicode(len_B1       & 0xFF));
    loop(z, len_B1)
        Z->next_ravel_Char(Unicode(B.get_byte_value(z+1)));

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR34(cValue_R B)
{
   // convert B = 4-byte Tag, 4-byte Len, len bytes Data
   // to      Z = Integer Tag, len bytes Data
   //
   //
   if (B.get_rank() != 1)   RANK_ERROR;
const ShapeItem len_B = B.element_count();
   if (len_B < 8)   LENGTH_ERROR;
   // throw DOMAIN ERROR if one of the vector items is not a byte
   loop(b, len_B)   B.get_byte_value(b);

ShapeItem bI = 0;
int32_t tag = 0;
   loop(bb, 4)   tag = tag << 8 | B.get_byte_value(bI++);

uint32_t len = 0;
   loop(bb, 4)   len = len << 8 | B.get_byte_value(bI++);
   if (len != (len_B - 8))   LENGTH_ERROR;

Value_P Z(len_B - 7, LOC);
   Z->next_ravel_Int(tag);
   loop(z, len_B - 8)   Z->next_ravel_Char(Unicode(B.get_byte_value(bI++)));

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR36(cValue_R B)
{
   if (B.get_rank() != 1)   RANK_ERROR;

   // a simple character item of B is a 1-character line, e.g. 'c' in
   // 36 ⎕CR 'ab' 'c' (Bugs37 #72)
   //
const ShapeItem len_B = B.element_count();
ShapeItem len_Z = B.element_count();
   loop(b, len_B)
       {
         if (B.is_character_cell(b))   { len_Z += 2;   continue; }
         const cValue & Bb = *B.get_pointer_value(b);
         if (Bb.get_rank() > 1)   RANK_ERROR;
         len_Z += 1 + Bb.element_count();
       }

UCS_string UZ;
   UZ.reserve(len_Z);
   loop(b, len_B)
       {
         if (B.is_character_cell(b))
            {
              UZ << B.get_char_value(b) << UNI_LF;
              continue;
            }
         const cValue & Bb = *B.get_pointer_value(b);
         UCS_string Ub(Bb);
         UZ << Ub << UNI_LF;
       }

Value_P Z(UZ, LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR38(cValue_R B)
{
   /*
      return a structured value with:

      i.  integer scalar B:   empty (i.e. with B empty rows)
      ii. 2×N matrix B:       members B[;1] and values B[;2]
   */

   if (B.is_scalar())   // return a structured value with B unused rows
      {
        APL_Integer capacity = B.get_near_int(0);
        if (capacity < 0)   DOMAIN_ERROR;
        if (capacity < 8)   return EmptyStruct(LOC);

        // round capacity up to next power of 2
        //
        APL_Integer p2;
        for (p2 = 8; p2 < capacity && p2 < 0x1000000000000;)   p2 += p2;
        if (capacity < p2)   capacity = p2;

        // capacity×2 must not overflow in the Shape (Bugs43 #40)
        if (capacity > LARGE_INT/2)
           {
             MORE_ERROR() << "38 ⎕CR N: N = " << capacity << " is too large";
             WS_FULL;
           }

        Shape shape_Z(ShapeItem(capacity), ShapeItem(2));
        Value_P Z(shape_Z, LOC);
        loop(c, capacity)
            {
              Z->next_ravel_0();
              Z->next_ravel_0();
            }

        Z->check_value(LOC);
        Z->set_member();
        return Z;
      }

   // convert unstructured array to structured value...
   //
   if (B.get_rank() != 2)   RANK_ERROR;
   if (B.get_cols() != 2)   LENGTH_ERROR;

const ShapeItem rows_B = B.get_rows();
ShapeItem valid_rows = B.get_member_count();

   // trust B's own row count as the capacity when it already looks like
   // one (Bugs30 #18): tf2_var() encodes a structured value's whole
   // member table, capacity rows and all, so recomputing capacity from
   // valid_rows here instead discarded that and silently grew it back
   // up from the (usually much smaller) valid-member count -- breaking
   // a 2⎕TF/⍎ round trip's ≡ and ⍴ even though )SAVE/)LOAD (which don't
   // go through this function) preserve capacity correctly. Only a
   // hand-built B with no such pre-sized capacity (too small, too few
   // rows for its own valid members, or not a power of 2) still falls
   // back to auto-sizing from valid_rows, as before.
   //
ShapeItem capacity = rows_B;
   if (capacity < 8 || capacity < valid_rows
       || (capacity & (capacity - 1)) != 0)
      {
        for (capacity = 8; capacity < valid_rows ;)   capacity += capacity;
        capacity += capacity;   // one more to use ≤ 50%
      }

const Shape shape_Z(capacity, 2);
Value_P Z(shape_Z, LOC);

   // fill with unused
   loop(c, capacity)
       {
         Z->next_ravel_0();
         Z->next_ravel_0();
       }

   loop(r, rows_B)
      {
        if (B.is_character_cell(2*r))   // valid row (1-character member)
           {
             UCS_string name(B.get_char_value(2*r));
             check_duplicate_member(*Z, name);
             Cell * data = Z->get_new_member(name);
             Cell cache;
             B.get_cravel(2*r + 1, cache).init_other(data, *Z, LOC);
           }
        else if (B.is_pointer_cell(2*r)) // valid row (string member)
           {
             UCS_string name(*B.get_pointer_value(2*r));
             check_duplicate_member(*Z, name);
             Cell * data = Z->get_new_member(name);
             Cell cache;
             B.get_cravel(2*r + 1, cache).init_other(data, *Z, LOC);
           }
      }

   Z->set_member();
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR39(cValue_R B)
{
   // structured value B to array Z.
   //
   if (B.get_rank() != 2)   RANK_ERROR;
   if (B.get_cols() != 2)   LENGTH_ERROR;

const ShapeItem rows_B = B.get_rows();
const ShapeItem valid_rows = B.get_member_count();

const Shape shape_Z(valid_rows, 2);
Value_P Z(shape_Z, LOC);

   loop(r, rows_B)
       {
         Cell cache_name;
         const Cell & name_cell = B.get_cravel(2*r, cache_name);
         if (name_cell.is_integer_cell())   continue;   // unused row

         Z->next_ravel_Cell(name_cell);

         Cell cache_data;
         const Cell & data_cell = B.get_cravel(2*r + 1, cache_data);
         if (Value_P B_sub = data_cell.try_pointer_value())   // non-leaf or nested leaf
            {
              if (B_sub->is_member())   // non-leaf
                 {
                   Value_P B_struct = do_CR39(*B_sub);
                   Z->next_ravel_Pointer(B_struct.get());
                 }
              else                      // leaf
                 {
                   Z->next_ravel_Pointer(B_sub.get());
                 }
            }
         else                                               // leaf
            {
              Z->next_ravel_Cell(data_cell);
            }
       }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR40(cValue_R B)
{
   // return boolean B as packed boolean Z
   //
const ShapeItem B_len = B.element_count() ;
   if (B_len <= Value::PACKED_MINIMUM_LENGHT)
      {
        MORE_ERROR() << "Only Boolean Arrays with more than "
                     << Value::PACKED_MINIMUM_LENGHT << " items can be packed";
        LENGTH_ERROR;
      }

   // Create Z with a full Cell-sized buffer so that explode() is always safe.
   //
Value_P Z(B.get_shape(), LOC);
uint64_t * bits = reinterpret_cast<uint64_t *>(&Z->get_wfirst());

   // round B_len up to the next multiple of 64
   //
const ShapeItem Z_len = (B_len + 63) >> 6;   // length in units of uint64_t

   // set all bits to 0, then some to 1...
   //
   loop(z, Z_len)   bits[z] = 0;

uint64_t chunk = 0;
uint64_t bit  = 1;
   loop(b, B_len)
       {
         if (!B.is_near_bool(b))   DOMAIN_ERROR;
         if (B.get_near_int(b))   chunk |= bit;
         bit += bit;
         if (bit == 0)   // uint64_t bit complete
            {
              bits[b >> 6] = chunk;
              chunk = 0;
              bit = 1;
            }
       }

    if (chunk)   bits[Z_len - 1] = chunk;   // rest bits

   Z->commit_ravel_Bool(B_len);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR41(cValue_R B)
{
   if (!B.is_packed())
      {
        MORE_ERROR() << "B is not packed in 41 ⎕CR B";
        DOMAIN_ERROR;
      }

Value_P Z(B.get_shape(), LOC);

const ShapeItem B_len = B.element_count();

   loop(b, B_len)
      Z->next_ravel_Int(B.get_int_value(b));

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR42_43(cValue_R B, bool parse)
{
const UCS_string ucs(B);
Token_string tos;

   // Bugs28 #100(h): the DOMAIN_ERROR inside the "if (ec)" branch below
   // used to sit INSIDE the try block that catches parser.parse()'s own
   // exceptions -- so for a B like "((" (where parser.parse() returns a
   // nonzero ErrorCode instead of throwing), that DOMAIN_ERROR's own
   // throw was immediately caught by the very catch clause meant only
   // for exceptions escaping parser.parse() itself, which then built
   // and threw a *second* DOMAIN ERROR describing the first one --
   // shown twice, and with the second one's )MORE text embedding the
   // first's raw numeric ErrorCode instead of its name. Capture the
   // ErrorCode from either source (return value or caught exception)
   // first, then report it exactly once, outside any try/catch.
   //
ErrorCode ec = ErrorCode(0);

   if (parse)   // parse ucs
      {
        Parser parser(PM_EXECUTE, LOC, false);
        try   { ec = parser.parse(ucs, tos, /* optimize */ true); }
        catch (const Error & err)   { ec = err.get_error_code(); }

        if (ec)
           {
             MORE_ERROR() << "the parser returned error code: "
                          << Error::error_name(ec);
             DOMAIN_ERROR;
           }
      }
   else          // tokenize ucs
      {
        Tokenizer tokenizer(PM_FUNCTION, LOC, /* macro */ false);

        try   { tokenizer.tokenize(ucs, tos); }
        catch (const Error & err)
           {
             MORE_ERROR() << "the tokenizer returned error code: "
                          << Error::error_name(err.get_error_code());
             DOMAIN_ERROR;
           }
      }

Value_P Z(tos.size(), LOC);
   loop(t, tos.size())
       {
         const Token & tok = tos[t];
         const TokenTag tag = tok.get_tag();
         Value_P ZZ(2, LOC);
         ZZ->next_ravel_Int(tag);   // the token tag

         switch(tok.get_ValueType())
            {
              case TV_CHAR:
                   {
                     ZZ->next_ravel_Char(tok.get_char_val());
                   }
                   break;

              case TV_INT:
                   {
                     ZZ->next_ravel_Int(tok.get_int_val());
                   }
                   break;

              case TV_FLT:
                   {
                     ZZ->next_ravel_Float(tok.get_flt_val());
                   }
                   break;

              case TV_CPX:
                   {
                     ZZ->next_ravel_Complex(tok.get_cpx_real(),
                                            tok.get_cpx_imag());
                   }
                   break;

              case TV_SYM:
                   {
                     const Symbol * sym = tok.get_sym_ptr();
                     Value_P Z2(sym->get_name(), LOC);
                     ZZ->next_ravel_Pointer(Z2.get());
                   }
                   break;

              case TV_FUN:
                   {
                     cFunction_P fun = tok.get_function();
                     Value_P Z2(fun->get_name(), LOC);
                     ZZ->next_ravel_Pointer(Z2.get());
                   }
                   break;

              case TV_VAL:
                   {
                     Value_P Z2 = tok.get_apl_val();
                     if (!Z2)   // null APL value
                        {
                          ZZ->next_ravel_0();
                        }
                     else
                        {
                          // not next_ravel_Pointer(): with optimize=true,
                          // Parser::parse() folds scalar literals into
                          // TOK_APL_VALUE* tokens holding a *simple*
                          // scalar, and next_ravel_Pointer() asserts
                          // !is_simple_scalar() (a simple scalar is
                          // always stored directly in a cell, never
                          // behind a PointerCell). next_ravel_Value()
                          // already handles both the simple-scalar and
                          // nested-scalar cases correctly.
                          //
                          ZZ->next_ravel_Value(Z2.get());
                        }
                   }
                   break;

              default: ZZ->next_ravel_0();       // only the token tag
            }

         ZZ->check_value(LOC);
         Z->next_ravel_Pointer(ZZ.get());
       }

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR44(cValue_R B)
{
Value_P Z(B.get_shape(), LOC);

   if (B.get_rank() > 1)         RANK_ERROR;
   if (B.element_count() == 0)   LENGTH_ERROR;

   loop(b, B.element_count())
       {
          UCS_string ucs_z;
          Cell cache;
          decode_CR44(ucs_z, B.get_cravel(b, cache));
          Value_P ZZ(ucs_z, LOC);
          Z->next_ravel_Pointer(ZZ.get());
       }

   return Z;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::decode_CR44(UCS_string & result, const Cell & cB)
{
   if (cB.is_integer_cell())         // token tag
      {
        const APL_Integer b      = cB.get_int_value();
        const TokenTag tag       = TokenTag(b);
        const TokenClass cls     = TokenClass(int(tag) & int(TC_MASK));
        const TokenValueType typ = TokenValueType(int(tag) & int(TV_MASK));

        const UCS_ASCII_string tag_name(tag);
        const UCS_ASCII_string class_name(cls);
        const UCS_ASCII_string type_name(typ);
        result << tag_name << UNI_L_PARENT << class_name << UNI_COMMA
               << UNI_SPACE << type_name << UNI_R_PARENT;
      }
   else if (Value_P v2 = cB.try_pointer_value())    // token ←→ (tag, value)
      {
        const cValue & B2 = *v2;
        if (B2.get_rank() > 1)   RANK_ERROR;

        if (B2.element_count() != 2)   LENGTH_ERROR;

        Cell cache_val, cache_tag;
        const Cell & cVal        = B2.get_cravel(1, cache_val);
        const Cell & cTag        = B2.get_cfirst(cache_tag);   // the tag
        const TokenTag tag       = TokenTag(cTag.get_int_value());
        const TokenClass cls     = TokenClass(int(tag) & int(TC_MASK));
        const TokenValueType typ = TokenValueType(int(tag) & int(TV_MASK));

        const UCS_ASCII_string tag_name(tag);
        result << (tag_name) << UNI_L_PARENT << UNI_SPACE;

        switch(typ)
            {
               case TV_NONE:  switch(cls)
                                 {
                                   case TC_ASSIGN: result << UNI_LEFT_ARROW;
                                                   break;
                                   default:        result << UNI_MINUS;
                                 }
                              break;

               case TV_CHAR:  result << cVal.get_char_value();
                              break;

               case TV_INT:   result << cVal.get_int_value();
                              break;

               case TV_FLT:   result << cVal.get_real_value();
                              break;

               case TV_CPX:   result << cVal.get_real_value() << UNI_J
                                     << cVal.get_imag_value();
                              break;

               case TV_FUN:   
               case TV_SYM:   if (!cVal.is_pointer_cell())   DOMAIN_ERROR;
                              {
                                const cValue & symbol = *cVal.get_pointer_value();
                                result << UCS_string(symbol);
                              }
                              break;

               case TV_LIN:   result << UNI_L_BRACK << cVal.get_int_value()
                                     << UNI_R_BRACK;
                              break;

               case TV_VAL:   // optional shape
                              value_CR44(result, *cVal.get_pointer_value());
                              break;

               case TV_INDEX: result << "[index]";
                              break;


               default:       DOMAIN_ERROR;
            }

        result << UNI_SPACE << UNI_R_PARENT;
      }
   else
      {
        MORE_ERROR() <<
        "Invalid item in 44 ⎕CR B. Expect integer (tag) or (tag value) (token)";
        DOMAIN_ERROR;
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::value_CR44(UCS_string & result, cValue_R value)
{
   // 1. shape prefix (unless scalar or vector)
   //
const uRank rank = value.get_rank();
const ShapeItem ec = value.element_count();
   if (rank > 1 || ec == 1)
      {
        loop(r, rank)
           {
             result << value.get_shape_item(r) << UNI_SPACE;
           }
         result.back() = UNI_RHO;
      }

   loop(e, ec)
       {
         if (result.size() > 60)   // long
            {
              result << " ...";
              break;
            }

          Cell cache;
          const  Cell & cell = value.get_cravel(e, cache);
          if (cell.is_character_cell())   // string or char
             {
               result << UNI_SINGLE_QUOTE << cell.get_char_value()
                      << UNI_SINGLE_QUOTE;
             }
          else if (cell.is_integer_cell())
             {
               result << cell.get_int_value();
             }
          else if (cell.is_float_cell())
             {
               result << cell.get_real_value();
             }
          else if (cell.is_complex_cell())
             {
               const APL_Float cr = cell.get_real_value();
               const APL_Float ci = cell.get_imag_value();
               if (ci == 0.0)
                  {
                    const APL_Float fl = floor(cr);
                    if (fl == cr && fl >= -9.0e18 && fl <= 9.0e18)
                       result << APL_Integer(fl);
                    else
                       result << cr;
                  }
               else
                  {
                    result << cr << UNI_J << ci;
                  }
             }
          else if (cell.is_pointer_cell())
             {
               result << "(...)";
             }
          else if (cell.is_lval_cell())
             {
               result << "(...)←";
             }
          else
             {
               FIXME;
             }

         result << UNI_SPACE;
       }

   result.pop_back();   // trailing blanf

}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::do_CR45(cValue_R B)
{
UCS_string prefix;   prefix << "├───";
   do_CR45_value(prefix, B);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::do_CR45_value(const UCS_string prefix, cValue_R B)
{
ostream & out = CERR;
UCS_string sub_prefix = prefix;   sub_prefix << "────";

   out << prefix << " " << voidP(&B) << endl;
   loop(b, B.nz_element_count())
       {
         if (Value_P v = B.try_pointer_value(b))
            {
              do_CR45_value(sub_prefix, *v);
            }
       }
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::is_UTF8_encodable(Unicode uni)
{
   if (uni >= 0xD800 && uni <= 0xDFFF)   return false;   // a surrogate
   return uni >= 0 && uni <= 0x10FFFF;
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::is_plain_string(const cValue * value)
{
   if (value->get_rank() != 1)   return false;   // not a vector
   loop(v, value->nz_element_count())
       {
         Cell cache;
         const Cell & cell = value->get_cravel(v, cache);
         if (!cell.is_character_cell())   return false;

         const Unicode uni = cell.get_char_value();
         if (uni < UNI_SPACE)           return false;   // control character
         if (uni == UNI_SINGLE_QUOTE)   return false;
         if (uni == UNI_DELETE)         return false;
         if (!is_UTF8_encodable(uni))   return false;   // Bugs38 #41

         // the caller emits the string between " " without any escaping,
         // so both the delimiter and the escape introducer of "..."
         // strings (see Tokenizer::tokenize_string2()) must be excluded
         // here; such strings then fall back to the (slower) '...' item
         // by item encoding in do_CR10_level()/do_CR10_variable().
         //
         if (uni == UNI_DOUBLE_QUOTE)   return false;
         if (uni == UNI_BACKSLASH)      return false;
       }

   return true;
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::use_quote(V_mode mode, const cValue * value, ShapeItem pos)
{
int char_len = 0;
int ascii_len = 0;

   for (; pos < value->element_count(); ++pos)
       {
         // if we are in '' mode then a single ASCII char
         // suffices to remain in that mode
         //
         if (ascii_len > 0 && mode == Vm_QUOT) return true;

         // if we are in a non-'' mode then 3 ASCII chars
         // suffice to enter '' mode
         //
         if (ascii_len >= 3)   return true;

         if (!value->is_character_cell(pos))   break;
         ++char_len;
         const Unicode uni = value->get_char_value(pos);
         if (uni >= ' ' && uni <= 0x7E)   ++ascii_len;
         else                             break;
       }

   // if all chars are ASCII then use '' mode
   //
   return (char_len == ascii_len);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::close_mode(UCS_string & rhs, V_mode mode)
{
   if      (mode == Vm_QUOT)   rhs << UNI_SINGLE_QUOTE;
   else if (mode == Vm_UCS)    rhs << UNI_R_PARENT;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::item_separator(UCS_string & line, V_mode from_mode, V_mode to_mode)
{
   if (from_mode == to_mode)   // separator in same mode (if any)
      {
        if      (to_mode == Vm_UCS)    line << UNI_SPACE;
        else if (to_mode == Vm_NUM)    line << UNI_SPACE;
      }
   else                // close old mode and open new one
      {
        close_mode(line, from_mode);
        if (from_mode != Vm_NONE)   line << UNI_COMMA;

        if      (to_mode == Vm_UCS)    line << "(,⎕UCS ";
        else if (to_mode == Vm_QUOT)   line << UNI_SINGLE_QUOTE;
      }
}
//────────────────────────────────────────────────────────────────────────────
UCS_string
Quad_CR::temp_varname()
{
char cc[40];
timeval tv;
   gettimeofday(&tv, 0);
   SPRINTF(cc, "⍙¯%X¯%X", uint32_t(tv.tv_sec), uint32_t(tv.tv_usec));
   usleep(1000);   // to make the timestamp unique;

const UTF8_string varname_utf(cc);
   return UCS_string(varname_utf);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::do_CR54(cValue_R B)
{
   // store the )SI entry at level B (0 = the oldest entry) as a structured
   // value into a new variable ∆TMP_N (N such that ∆TMP_N is not yet used)
   // and return its name.
   //
   if (B.get_rank() > 1)          RANK_ERROR;
   if (B.element_count() != 1)    LENGTH_ERROR;

const APL_Integer level = B.get_near_int(0);
const StateIndicator * si = Workspace::SI_top();
   for (; si; si = si->get_parent())   if (si->get_level() == level)   break;

   if (si == 0)
      {
        MORE_ERROR() << "54 ⎕CR B: no )SI entry at level B=" << level;
        DOMAIN_ERROR;
      }

Value_P Z = SI_entry_value(*si);
   Z->check_value(LOC);

   // find an unused name ∆TMP_N. A name that is localized somewhere on the
   // )SI is not unused (its value would disappear with the SI entry).
   //
   for (APL_Integer n = 1;; ++n)
       {
         UCS_string name(UTF8_string("∆TMP_"));
         name << n;
         const Symbol * old = Workspace::lookup_existing_symbol(name);
         if (old && !old->is_erased())   continue;

         Symbol * sym = Workspace::lookup_symbol(name);
         Assert(sym);
         sym->assign(Z, false, LOC);
         return Value_P(name, LOC);
       }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::add_member(Value & Z, const char * name, Value_P val)
{
const UTF8_string name_utf(name);
Cell * data = Z.get_new_member(UCS_string(name_utf));

   // only simple scalars are stored in the member itself. A nested scalar
   // (e.g. ⊂1 2) is a pointer to the scalar, so that 55 ⎕CR can tell it
   // from a non-scalar (e.g. 1 2)
   //
   if (val->is_simple_scalar())
      {
        Cell cache;
        val->get_cfirst(cache).init_other(data, Z, LOC);
      }
   else
      {
        new (data) PointerCell(val.get(), Z);
      }
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::text_lines(const UCS_string & text)
{
Value_P Z(text, LOC);
   Z->check_value(LOC);
   if (text.size() == 0)   return Z;

   // do_CR35() leaves its result to the check_value() in eval_AB()
   //
Value_P lines = do_CR35(*Z);
   lines->check_value(LOC);
   return lines;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::SI_entry_value(const StateIndicator & si)
{
Value_P Z = EmptyStruct(LOC);
const Executable & exec = *si.get_executable();

   add_member(*Z, "level",      APL_Integer(si.get_level()));
   add_member(*Z, "PC",         APL_Integer(si.get_PC()));
   add_member(*Z, "line",       APL_Integer(exec.get_line(si.get_PC())));
   add_member(*Z, "executable", executable_value(si));
   add_member(*Z, "current_stack", prefix_value(si));
   add_member(*Z, "error",      error_value(si));
   add_member(*Z, "locals",     locals_value(si));
   add_member(*Z, "owns_lambda", APL_Integer(si.owns_lambda ? 1 : 0));
   add_member(*Z, "safe_execution_depth",
                                 APL_Integer(si.get_safe_execution_depth()));
   add_member(*Z, "EB_B_failure", si.get_EB_B_failure());
   add_member(*Z, "void_on_orphan_branch",
                                 APL_Integer(si.get_void_on_orphan_branch()));

   // the derived functions (e.g. +/ or F¨) that the tokens of current_stack
   // may refer to
   //
// (a structured value with members F1, F2, ..., see prefix_value())
//
const DerivedFunctionCache & cache = si.fun_oper_cache;
Value_P derived = EmptyStruct(LOC);
   loop(d, cache.size())
       {
         char name[20];
         SPRINTF(name, "F%d", int(d + 1));
         add_member(*derived, name, function_value(cache[d]));
       }
   derived->check_value(LOC);
   add_member(*Z, "fun_oper_cache", derived);

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::executable_value(const StateIndicator & si)
{
Value_P Z = EmptyStruct(LOC);
const Executable & exec = *si.get_executable();

   switch(exec.get_parse_mode())
      {
        case PM_FUNCTION:
             {
               add_member(*Z, "parse_mode", UCS_string(UTF8_string("FUNCTION")));
               const UserFunction * ufun = exec.get_exec_ufun();
               Assert(ufun);
               add_member(*Z, "function", function_value(*ufun));

               // a macro is identified by its number (and has no text that
               // would be of interest)
               //
               if (!ufun->is_macro())
                  add_member(*Z, "text", text_lines(ufun->canonical(false)));
             }
             break;

        // ◊ and ⍎ are not bound to a symbol: their executable is created
        // again from its text, and the body (to which the PC and the parser
        // stack refer) checks that it is the same.
        //
        case PM_STATEMENT_LIST:
             add_member(*Z, "parse_mode",
                        UCS_string(UTF8_string("STATEMENT_LIST")));
             add_member(*Z, "text", exec.get_text(0));
             add_member(*Z, "body", body_value(exec));
             break;

        case PM_EXECUTE:
             add_member(*Z, "parse_mode", UCS_string(UTF8_string("EXECUTE")));
             add_member(*Z, "text", exec.get_text(0));
             add_member(*Z, "body", body_value(exec));
             break;

        default: FIXME;
      }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::body_value(const Executable & exec)
{
   // a structured value with members B1, B2, ... (and not a vector, see
   // prefix_value())
   //
const Token_string & body = exec.get_body();
Value_P Z = EmptyStruct(LOC);
   loop(b, body.size())
      {
        char name[20];
        SPRINTF(name, "B%d", int(b + 1));
        add_member(*Z, name, token_value(body[b]));
      }
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::prefix_value(const StateIndicator & si)
{
const Prefix & prefix = si.current_stack;
Value_P Z = EmptyStruct(LOC);

   add_member(*Z, "PC",           APL_Integer(prefix.get_PC()));
   add_member(*Z, "assign_state", APL_Integer(prefix.get_assign_state()));
   add_member(*Z, "action",       APL_Integer(prefix.action));
   add_member(*Z, "lookahead_PC", APL_Integer(prefix.get_lookahead_PC()));
   add_member(*Z, "prefix_len",   APL_Integer(prefix.prefix_len));
   if (prefix.restart_PC != Prefix_PC_invalid)
      add_member(*Z, "restart_PC", APL_Integer(prefix.restart_PC));

   // the lookahead tokens, in the order of )SAVE (see save_Parser())
   //
   // tokens is a structured value with members T1, T2, ... (and not a
   // vector of structured values, which 10 ⎕CR (and therefore )DUMP) would
   // turn into plain matrices).
   //
const int len = prefix.ssize();
Value_P tokens = EmptyStruct(LOC);
   loop(s, len)
      {
        char name[20];
        SPRINTF(name, "T%d", int(s + 1));
        add_member(*tokens, name, token_value(prefix.at(len - s - 1)));
      }
   tokens->check_value(LOC);
   add_member(*Z, "tokens", tokens);

   add_member(*Z, "saved_MISC", token_value(prefix.saved_MISC));

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::error_value(const StateIndicator & si)
{
const Error & error = StateIndicator::get_error(&si);
Value_P Z = EmptyStruct(LOC);

const ErrorCode code = error.get_error_code();
   add_member(*Z, "code", APL_Integer(code));
   add_member(*Z, "name", UCS_string(UTF8_string(Error::error_name(code))));
   add_member(*Z, "error_line_1", error.get_error_line_1());
   add_member(*Z, "error_line_2", error.get_error_line_2());
   add_member(*Z, "left_caret",   APL_Integer(error.get_left_caret()));
   add_member(*Z, "right_caret",  APL_Integer(error.get_right_caret()));
   add_member(*Z, "show_locked",  APL_Integer(error.get_show_locked()));

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
/// return how often \b sym is pushed when \b ufun is called (see also
/// Workspace::repair_SI_levels())
static int
count_pushes(const UserFunction * ufun, const Symbol * sym)
{
   if (ufun == 0)   return 0;

const UserFunction_header & header = ufun->get_header();
int count = 0;
   loop(l, header.get_label_count())
       if (header.get_label(l).sym == sym)   ++count;
   loop(l, header.local_var_count())
       if (header.get_local_var(l) == sym)   ++count;
   if (header.B()  == sym)   ++count;
   if (header.X()  == sym)   ++count;
   if (header.RO() == sym)   ++count;
   if (header.LO() == sym)   ++count;
   if (header.A()  == sym)   ++count;
   if (header.Z()  == sym)   ++count;
   return count;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::locals_value(const StateIndicator & si)
{
const UserFunction * ufun = si.get_executable()->get_exec_ufun();
   if (ufun == 0)   return EmptyStruct(LOC);   // no local names

   // the names that si has localized (labels are not: they are constant)
   //
const UserFunction_header & header = ufun->get_header();
std::vector<Symbol *> names;
   if (header.Z())    names.push_back(header.Z());
   if (header.A())    names.push_back(header.A());
   if (header.LO())   names.push_back(header.LO());
   if (header.RO())   names.push_back(header.RO());   // like prepare_SI_entry()
   if (header.X())    names.push_back(header.X());
   if (header.B())    names.push_back(header.B());
   loop(l, header.local_var_count())
       names.push_back(const_cast<Symbol *>(header.get_local_var(l)));

   // Z is a structured value with one member L1, L2, ... per local name
   // (in the order above), and the name is member name of that member.
   // The local names themselves (e.g. ⍵ or ⎕IO) are not used as member
   // names of Z, since they cannot be written as Z.name in 10 ⎕CR (and
   // therefore in )DUMP).
   //
Value_P Z = EmptyStruct(LOC);
   loop(n, names.size())
       {
         Symbol & sym = *names[n];

         // the value stack of sym is: its global value(s) followed by one
         // item for every push by an )SI entry, the oldest entry first.
         //
         int total = 0;   // pushes of all SI entries
         int upto  = 0;   // pushes of the SI entries up to (and incl.) si
         for (const StateIndicator * s = Workspace::SI_top(); s;
              s = s->get_parent())
             {
               const int pushes =
                    count_pushes(s->get_executable()->get_exec_ufun(), &sym);
               total += pushes;
               if (s->get_level() <= si.get_level())   upto += pushes;
             }

         Value_P item = EmptyStruct(LOC);
         add_member(*item, "name", sym.get_name());

         const int idx = sym.value_stack_size() - total + upto - 1;
         if (idx < 0 || idx >= sym.value_stack_size())   // inconsistent
            {
              add_member(*item, "name_class", APL_Integer(-1));
            }
         else
            {
              const ValueStackItem & vsi = sym[idx];
              // name_class like ⎕NC: 0 (unused) ... 5 (system variable)
              add_member(*item, "name_class",
                         APL_Integer(vsi.get_NC() & NC_case_mask));
              switch(vsi.get_NC())
                 {
                   case NC_VARIABLE:
                        if (const cValue * val = vsi.get_val_cptr())
                           add_member(*item, "value", CLONE(val, LOC));
                        break;

                   case NC_FUNCTION:
                   case NC_OPERATOR:
                        if (const Function * fun = vsi.get_function())
                           add_member(*item, "value", function_value(*fun));
                        break;

                   case NC_LABEL:
                        add_member(*item, "value",
                                   APL_Integer(vsi.get_label()));
                        break;

                   case NC_SYSTEM_VAR:
                        add_member(*item, "key", APL_Integer(vsi.get_key()));
                        break;

                   default: break;   // e.g. NC_UNUSED_USER_NAME
                 }
            }

         item->check_value(LOC);
         char member[20];
         SPRINTF(member, "L%d", int(n + 1));
         add_member(*Z, member, item);
       }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::token_value(const Token_loc & tloc)
{
const Token & tok = tloc.get_token();
Value_P Z = EmptyStruct(LOC);

   add_member(*Z, "PC",       APL_Integer(tloc.get_PC()));
   add_member(*Z, "tag",      APL_Integer(tok.get_tag()));
   add_member(*Z, "tag_name", tok.tag_name());

   switch(tok.get_ValueType())
      {
        case TV_NONE: break;

        case TV_CHAR: add_member(*Z, "value",
                                 CharScalar(tok.get_char_val(), LOC));
                      break;

        case TV_INT:  add_member(*Z, "value",
                                 APL_Integer(tok.get_int_val()));
                      break;

        case TV_FLT:  add_member(*Z, "value",
                                 FloatScalar(tok.get_flt_val(), LOC));
                      break;

        case TV_CPX:  add_member(*Z, "value",
                                 ComplexScalar(tok.get_cpx_real(),
                                               tok.get_cpx_imag(), LOC));
                      break;

        case TV_SYM:  add_member(*Z, "symbol",
                                 tok.get_sym_ptr()->get_name());
                      break;

        case TV_LIN:  add_member(*Z, "line",
                                 APL_Integer(tok.get_fun_line()));
                      break;

        case TV_VAL:  if (Value_P val = tok.get_apl_val())
                         add_member(*Z, "value", CLONE(val.get(), LOC));
                      break;

        case TV_INDEX:
             {
               // the items of the index in internal order (i.e. like
               // )SAVE does), elided items (e.g. in A[;1]) as ⍬
               //
               const IndexExpr & idx = tok.get_index_val();
               const ShapeItem rank = idx.get_rank();
               Value_P items(rank, LOC);
               Value_P elided(rank, LOC);
               loop(i, rank)
                   {
                     const cValue * val = idx.get_axis_value(rank - i - 1);
                     if (val)
                        {
                          Value_P sub = CLONE(val, LOC);
                          items->next_ravel_Value(sub.get());
                          elided->next_ravel_0();
                        }
                     else
                        {
                          Value_P sub = Idx0(LOC);
                          items->next_ravel_Pointer(sub.get());
                          elided->next_ravel_1();
                        }
                   }
               if (rank == 0)   // not expected, but harmless
                  {
                    items  = Idx0(LOC);
                    elided = Idx0(LOC);
                  }
               items->check_value(LOC);
               elided->check_value(LOC);
               add_member(*Z, "index",  items);
               add_member(*Z, "elided", elided);
               if (idx.get_assign_state() != ASS_none)
                  add_member(*Z, "index_assign",
                             APL_Integer(idx.get_assign_state()));
             }
             break;

        case TV_FUN:  if (cFunction_P fun = tok.get_function())
                         add_member(*Z, "function", function_value(*fun));
                      break;

        default: FIXME;
      }

   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Symbol *
Quad_CR::ufun_symbol(const UserFunction * ufun, int & depth)
{
   // see also XML_Saving_Archive::save_Function_name()
   //
Symbol * sym = Workspace::lookup_existing_symbol(ufun->get_name());
   depth = sym ? sym->get_exec_ufun_depth(ufun) : -1;
   if (depth >= 0)   return sym;

   // a named lambda, e.g. L←{÷⍵}, is called λ1 internally: find the
   // (global) symbol that holds it. Not a local name that holds it (e.g.
   // the operand ⍶ of a macro, or a local L←{÷⍵}): such a lambda is
   // described by its text and found again in the body of its function
   // (see find_lambda()), since the local name does not exist (yet) when
   // 55 ⎕CR needs the lambda.
   //
   if (ufun->is_lambda())
      {
        const std::vector<const Symbol *> all = Workspace::get_all_symbols();
        loop(a, all.size())
            {
              Symbol * s = const_cast<Symbol *>(all[a]);
              depth = s->get_exec_ufun_depth(ufun);
              if (depth == 0)   return s;
            }
      }

   depth = -1;
   return 0;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::function_value(const Function & fun)
{
Value_P Z = EmptyStruct(LOC);
const UserFunction * ufun = fun.get_func_ufun();

   if (fun.is_macro())
      {
        Assert(ufun);
        add_member(*Z, "kind",      UCS_string(UTF8_string("macro")));
        add_member(*Z, "macro_num", APL_Integer(ufun->get_macnum()));
      }
   else if (fun.is_derived())
      {
        const DerivedFunction & dfn =
                                static_cast<const DerivedFunction &>(fun);
        add_member(*Z, "kind", UCS_string(UTF8_string("derived")));

        // where the derived function is: member F<index> of fun_oper_cache
        // of the )SI entry at level owner_level (so that 55 ⎕CR can refer
        // to the same derived function, e.g. in a token or in an operand ⍶)
        //
        for (const StateIndicator * si = Workspace::SI_top(); si;
             si = si->get_parent())
            {
              const DerivedFunctionCache & cache = si->fun_oper_cache;
              int index = -1;
              loop(d, cache.size())
                  if (&cache[d] == &dfn)   { index = d;   break; }
              if (index == -1)   continue;

              add_member(*Z, "owner_level", APL_Integer(si->get_level()));
              add_member(*Z, "index",       APL_Integer(index + 1));
              break;
            }

        if (cFunction_P oper = dfn.get_OPER())
           add_member(*Z, "OPER", function_value(*oper));

        if (Value_P lo_val = dfn.get_bound_LO_value())
           add_member(*Z, "LO_value", CLONE(lo_val.get(), LOC));
        else if (cFunction_P lo = dfn.get_LO())
           add_member(*Z, "LO", function_value(*lo));

        if (Value_P ro_val = dfn.get_bound_RO_value())
           add_member(*Z, "RO_value", CLONE(ro_val.get(), LOC));
        else if (cFunction_P ro = dfn.get_RO())
           add_member(*Z, "RO", function_value(*ro));

        if (const cValue * axis = dfn.get_AXIS())
           add_member(*Z, "AXIS", CLONE(axis, LOC));
      }
   else if (ufun)   // ∇-function or lambda
      {
        int depth = -1;
        if (const Symbol * sym = ufun_symbol(ufun, depth))   // named
           {
             add_member(*Z, "kind", UCS_string(UTF8_string("defined")));
             add_member(*Z, "name", sym->get_name());
             add_member(*Z, "symbol_level", APL_Integer(depth));

             // a function in a local name (e.g. made by ⎕FX in the function
             // that localizes the name) exists only in that )SI entry: its
             // text is needed to create it again (see prepare_rest())
             //
             if (depth > 0 && !ufun->is_macro())
                add_member(*Z, "text", text_lines(ufun->canonical(false)));
           }
        else                                                 // anonymous
           {
             add_member(*Z, "kind", UCS_string(UTF8_string("lambda")));
             add_member(*Z, "name", ufun->get_name());
             add_member(*Z, "text", text_lines(ufun->canonical(false)));
           }
      }
   else if (fun.is_native())   // a native function (A ⎕FX B)
      {
        // like a defined function: the name and the level in the value
        // stack of its symbol (which )LOAD has made again with ⎕FX)
        //
        add_member(*Z, "kind", UCS_string(UTF8_string("native")));
        add_member(*Z, "name", fun.get_name());
        APL_Integer level = -1;
        if (const Symbol * sym = Workspace::lookup_existing_symbol(
                                                           fun.get_name()))
           {
             loop(l, sym->value_stack_size())
                {
                  const ValueStackItem & vsi = (*sym)[l];
                  if ((vsi.get_NC() == NC_FUNCTION ||
                       vsi.get_NC() == NC_OPERATOR) &&
                      vsi.get_function() == &fun)   { level = l;   break; }
                }
           }
        add_member(*Z, "symbol_level", level);
      }
   else   // primitive or quad function
      {
        add_member(*Z, "kind", UCS_string(UTF8_string("primitive")));
        add_member(*Z, "name", ID::get_name_UCS(fun.get_Id()));
        add_member(*Z, "id",   APL_Integer(fun.get_Id()));
      }

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
/// the checked data of one )SI entry for 55 ⎕CR
struct Quad_CR::SI_restore
{
   /// one name localized by the )SI entry, with its value
   struct Local
      {
        Symbol      * sym;          ///< the local name
        int           name_class;   ///< like ⎕NC
        Value_P       value;        ///< if name_class == 2
        cFunction_P   function;     ///< if name_class ∈ 3 4
        bool          owns_lambda;  ///< function is a new lambda (ref'd)
        bool          owns_fun;     ///< function was fixed from its text
      };

   /// constructor
   SI_restore()
   : level(-1),
     exec(0),
     owns_exec(false),
     ufun(0),
     owns_lambda(false),
     PC(Prefix_PC_0),
     assign_state(ASS_none),
     action(RA_CONTINUE),
     lookahead_PC(Prefix_PC_invalid),
     prefix_len(0),
     restart_PC(Prefix_PC_invalid),
     error(E_NO_ERROR, LOC),
     void_on_orphan_branch(false)
   {}

   /// destructor: free the indices (if any) of the tokens and the new
   /// lambdas (if any) that were not pushed
   ~SI_restore()
      {
        loop(t, tokens.size())   free_index(tokens[t]);
        free_index(saved_MISC);
        if (owns_lambda)   release_lambda(ufun);
        if (owns_exec)     delete exec;
        loop(l, locals.size())
            {
              if (locals[l].owns_lambda)
                 release_lambda(locals[l].function->get_func_ufun());
              if (locals[l].owns_fun)
                 delete locals[l].function->get_func_ufun();
            }
      }

   /// release a lambda made by new_lambda()
   static void release_lambda(const UserFunction * lambda)
      { const_cast<UserFunction *>(lambda)->decrement_refcount(LOC); }

   /// free the IndexExpr of tloc, if any
   static void free_index(Token_loc & tloc)
      {
        if (tloc.get_ValueType() == TV_INDEX)
           {
             IndexExpr & idx = tloc.get_token().get_index_val();
             tloc.copy(Token_loc(Token(), Function_PC_0), LOC);
             delete &idx;
           }
      }

   /// the level of the )SI entry when 54 ⎕CR was made (to which the
   /// owner_level of derived functions refer)
   APL_Integer level;

   /// the derived functions of the )SI entry (re-created from its
   /// fun_oper_cache, moved into the entry by push_SI_entry())
   DerivedFunctionCache fun_oper_cache;

   /// the (original) levels and the derived functions of the entries below
   /// (in the same chain), to which derived functions may refer
   std::vector< std::pair<APL_Integer, const DerivedFunctionCache *> > below;

   /// the executables of the entries below (in the same chain), the oldest
   /// first, in whose bodies anonymous lambdas may be (e.g. an operand ⍶
   /// that was passed on by a macro)
   std::vector<const Executable *> below_execs;

   /// the executable of the )SI entry (a function or a ⍎)
   const Executable * exec;

   /// true if exec is a new ⍎ (made by ExecuteList::fix()) that was not
   /// pushed (yet)
   bool owns_exec;

   /// the function of the )SI entry (0 for ⍎)
   const UserFunction * ufun;

   /// true if ufun is a new lambda (made by new_lambda())
   bool owns_lambda;

   /// the program counter
   Prefix_PC PC;

   /// the local names with their values, in the order of pushing them
   std::vector<Local> locals;

   /// the parser state
   Assign_state assign_state;
   R_action action;                        ///< the parser state
   Prefix_PC lookahead_PC;                 ///< the parser state
   int prefix_len;                         ///< the parser state
   Prefix_PC restart_PC;                   ///< the parser state
   std::vector<Token_loc> tokens;          ///< the parser stack
   Token_loc saved_MISC;                   ///< the parser state

   /// the error that has suspended the )SI entry
   Error error;

   /// see StateIndicator
   UCS_string EB_B_failure;

   /// see StateIndicator
   bool void_on_orphan_branch;
};
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::dump_SI(ostream & out)
{
   // write the )SI as:
   //
   // ⍝ )SI with N levels: L immediate execution lines ... (see below)
   // ⍝ structured variable ∆SI              ⍝ one block per chain
   //   ∆SI.E0.level←0                        ⍝ E0: the immediate execution
   //   ∆SI.E1.level←1                        ⍝ line, E1…En: the entries above
   //   ...
   // ⍝ end of structured variable ∆SI
   // 55 ⎕CR '∆SI'
   // )ERASE ∆SI
   // ...                                     ⍝ the next chain
   // ⍝ end of )SI
   //
   // A chain is an immediate execution entry (which replaces the 55 ⎕CR
   // line when )LOAD executes it) and the function entries above it. A chain without functions
   // (e.g. a failed statement in immediate execution) has nothing to restore.
   // Since every chain is a self-contained block, the user can delete the
   // blocks of the newer chains (like → would remove them).
   //
const StateIndicator * top = Workspace::SI_top();
   if (top == 0)   return;   // no )SI
const int levels = top->get_level() + 1;

std::vector<const StateIndicator *> entries;   // the oldest first
   for (const StateIndicator * si = Workspace::SI_top(); si;
        si = si->get_parent())   entries.insert(entries.begin(), si);

std::vector< std::vector<const StateIndicator *> > chains;
UCS_string reason;   // why the )SI cannot be saved (if it cannot)
   loop(e, entries.size())
      {
        const StateIndicator * si = entries[e];
        switch(si->get_parse_mode())
           {
             case PM_STATEMENT_LIST:   // start of a new chain (E0)
                  chains.push_back(std::vector<const StateIndicator *>());
                  chains.back().push_back(si);
                  break;

             case PM_FUNCTION:
             case PM_EXECUTE:   // ⍎ (⎕EA etc. are refused below)
                  if (chains.size())   chains.back().push_back(si);
                  else   reason = UTF8_string("no immediate execution entry");
                  break;

             default:
                  reason = UTF8_string("an )SI entry of an unknown kind");
           }
      }

   // ⍎, ⎕EA, and ⎕EC refuse )DUMP (see Bif_F1_EXECUTE::execute_command()).
   // As a safeguard against other ways of executing )DUMP from a running
   // statement: then the top entry and its chain are not suspended but
   // running (the top entry has no error), and they are not saved. These
   // are also the only entries in safe execution (e.g. of ⎕EA) that could
   // be on the )SI, since an error in safe execution unwinds the )SI up to
   // the entry that has started it.
   //
int running = 0;   // the levels of the running statement (if any)
   if (reason.size() == 0 && chains.size() &&
       StateIndicator::get_error(top).get_error_code() == E_NO_ERROR)
      {
        running = chains.back().size();   // incl. its immediate execution
        chains.pop_back();
      }

   // the values of the entries (as 54 ⎕CR would make them), and their names
   //
// the error of the top entry (which a failed check below would overwrite)
//
const Error top_error = StateIndicator::get_error(top);
const UCS_string top_more = Workspace::more_error();

// a chain that cannot be restored is not saved (with the reason why), but
// the other chains are (each chain is restored by its own 55 ⎕CR)
//
std::vector< std::vector<Value_P> > values(chains.size());
std::vector<UCS_string> failed(chains.size());   // why chain c is not saved
   for (size_t c = 0; reason.size() == 0 && c < chains.size(); ++c)
       {
         // an immediate execution line without function or ⍎ entries above
         // it (e.g. a failed 1÷0) is restored like the others (it is then
         // the top entry, and must have failed)
         //

         loop(f, chains[c].size())
            {
              Value_P V = SI_entry_value(*chains[c][f]);
              V->check_value(LOC);

              // can 55 ⎕CR restore V? (also checks the order of entries).
              // A failed check throws an APL error, which must not be
              // printed (as in safe execution, see update_error_info()).
              //
              struct Silent   // restores safe_execution_depth of top
                 {
                   Silent(StateIndicator & s)
                   : si(s), old_depth(s.safe_execution_depth)
                   { si.safe_execution_depth = old_depth + 1; }

                   ~Silent()
                   { si.safe_execution_depth = old_depth; }

                   StateIndicator & si;
                   const int old_depth;
                 } silent(*const_cast<StateIndicator *>(top));

              try
                 {
                   SI_restore R;
                   loop(b, f)   // the live entries below
                      {
                        R.below.push_back(std::make_pair(
                              APL_Integer(chains[c][b]->get_level()),
                              &chains[c][b]->fun_oper_cache));
                        R.below_execs.push_back(
                              chains[c][b]->get_executable());
                      }
                   const Executable * caller = f ? chains[c][f - 1]
                                                   ->get_executable() : 0;
                   prepare_SI_entry(R, *V,
                                    size_t(f) == chains[c].size() - 1,
                                    caller);
                 }
              catch (const Error & err)
                 {
                   // throw_apl_error() has stored err in the top entry;
                   // restore its own error (and )MORE) below
                   //
                   UCS_string why = Workspace::more_error();
                   if (why.size() == 0)
                      why = UTF8_string(Error::error_name(
                                                 err.get_error_code()));
                   Workspace::more_error().clear();

                   // strip the "55 ⎕CR B: " prefix of the )MORE text
                   //
                   const UCS_string prefix(UTF8_string("55 ⎕CR B: "));
                   if (why.starts_with(prefix))
                      why = UCS_string(why, prefix.size(),
                                       why.size() - prefix.size());
                   failed[c] = why;
                   values[c].clear();
                   break;
                 }

              values[c].push_back(V);
            }
       }

   StateIndicator::get_error(const_cast<StateIndicator *>(top)) = top_error;
   Workspace::more_error() = top_more;

   if (reason.size())
      {
        out << "⍝ )SI with " << levels << (levels == 1 ? " level" : " levels")
            << " not saved: " << reason
            << endl << endl;
        return;
      }

   // e.g. ⍝ )SI with 2 levels: 1 immediate execution line (restored by
   //      55 ⎕CR) and 1 function or ⍎ entry
   //
   {
     int lines = 0;     // immediate execution lines with entries above
     int funs = 0;      // function or ⍎ entries
     int bad = 0;       // levels of chains that cannot be restored
     loop(c, chains.size())
        {
          if (values[c].size())   { ++lines;   funs += values[c].size() - 1; }
          else if (failed[c].size())   bad += chains[c].size();
        }

     out << "⍝ )SI with " << levels << (levels == 1 ? " level: " : " levels: ")
         << lines << " immediate execution line"
         << (lines == 1 ? "" : "s") << " (restored by 55 ⎕CR) and "
         << funs << " function or ⍎ entr" << (funs == 1 ? "y" : "ies");
     if (bad)
        out << ", " << bad << (bad == 1 ? " level" : " levels")
            << " that cannot be restored (see below)";
     if (running)
        out << ", " << running << (running == 1 ? " level" : " levels")
            << " of the statement that runs )DUMP (not restored)";
     out << endl;
   }

   // the name of the variable: ∆SI, or ∆SI_N if ∆SI is used (e.g. by the
   // user or localized in a suspended function). The variable is erased
   // after each chain, so all chains can use the same name.
   //
UCS_string name(UTF8_string("∆SI"));
   for (int n = 2;; ++n)
       {
         const Symbol * old = Workspace::lookup_existing_symbol(name);
         if (old == 0 || old->is_erased())   break;
         name = UCS_string(UTF8_string("∆SI_"));
         name << n;
       }

   loop(c, chains.size())
      {
        if (failed[c].size())   // e.g. a native function in a token
           {
             out << "⍝ not restored: " << chains[c][0]->get_executable()
                                                    ->get_text(0)
                 << ": " << failed[c] << endl;
             continue;
           }

        if (values[c].size() == 0)   continue;   // nothing to restore

        Value_P chain = EmptyStruct(LOC);
        loop(f, values[c].size())
           {
             UCS_string member(UTF8_string("E"));   // E0: the line
             member << f;
             add_member(*chain, UTF8_string(member).c_str(), values[c][f]);
           }
        chain->check_value(LOC);

        UCS_string_vector CR10;
        do_CR10_variable(CR10, name, chain.get());
        out << "⍝ structured variable " << name << endl;
        loop(l, CR10.size())   out << "  " << CR10[l] << endl;
        out << "⍝ end of structured variable " << name << endl
            << "55 ⎕CR '" << name << "'" << endl
            << ")ERASE " << name << endl;
      }

   out << "⍝ end of )SI" << endl << endl;
}
//────────────────────────────────────────────────────────────────────────────
Token
Quad_CR::do_CR55(cValue_R B)
{
   // push the )SI entries in the variables named in B (made by 54 ⎕CR, the
   // oldest first) on top of the )SI entry that calls 55 ⎕CR, like a call
   // of the function of the oldest entry from that statement would do, but
   // continuing at the point where the entries were interrupted. The top
   // entry is then suspended again by its error.
   //
   // B is the name of one variable or a nested vector of names. A variable
   // with members E1, E2, ... (as )DUMP writes them) stands for the entries
   // in these members (one chain of )SI entries, the oldest first).
   //
UCS_string_vector names;
   if (B.is_char_string())   names.push_back(UCS_string(B));
   else if (B.get_rank() <= 1)
      {
        loop(b, B.element_count())
           {
             Cell cache;
             Value_P name = B.get_cravel(b, cache).try_pointer_value();
             if (!name || !name->is_char_string())
                {
                  MORE_ERROR() << "55 ⎕CR B: B[" << b << "] is not a name";
                  DOMAIN_ERROR;
                }
             names.push_back(UCS_string(*name));
           }
      }
   else   RANK_ERROR;

   if (names.size() == 0)   LENGTH_ERROR;

   // 55 ⎕CR is only allowed in immediate execution (where the result of the
   // oldest entry goes, when it returns)
   //
const StateIndicator * caller = Workspace::SI_top();
   if (caller == 0 || caller->get_parse_mode() != PM_STATEMENT_LIST ||
       caller->get_safe_execution_depth())
      {
        MORE_ERROR() << "55 ⎕CR B is only allowed in immediate execution";
        DOMAIN_ERROR;
      }

   // 55 ⎕CR is only allowed in the )LOAD of a workspace written by )DUMP.
   // The structured variables that it reads are then those in the file, and
   // changing them means hand-editing the file. Elsewhere they could be
   // changed by ordinary assignments and 55 ⎕CR would have to defend against
   // every conceivable forgery.
   //
   if (InputFile::current_file() == 0 ||
       !InputFile::current_file()->copy_filter.loading)
      {
        MORE_ERROR() << "55 ⎕CR B is only allowed in the )LOAD of a"
                        " workspace written by )DUMP";
        DOMAIN_ERROR;
      }

   // the structured values
   //
std::vector<const cValue *> entries;
   loop(n, names.size())
      {
        const Symbol * sym = Workspace::lookup_existing_symbol(names[n]);
        const cValue * V = 0;
        if (sym && sym->get_NC() == NC_VARIABLE)   V = sym->get_val_cptr();
        if (V == 0 || !V->is_member())
           {
             MORE_ERROR() << "55 ⎕CR B: " << names[n]
                          << " is not a variable made by 54 ⎕CR";
             DOMAIN_ERROR;
           }

        if (V->get_member_data(UCS_string(UTF8_string("level"))))
           {
             entries.push_back(V);   // a single entry
             continue;
           }

        // a chain E1, E2, ...
        //
        if (!V->get_member_data(UCS_string(UTF8_string("E0"))) &&
            !V->get_member_data(UCS_string(UTF8_string("E1"))))
           {
             MORE_ERROR() << "55 ⎕CR B: " << names[n]
                          << " has neither a member level nor E0 or E1";
             DOMAIN_ERROR;
           }

        // E0 (optional) is the immediate execution line of the chain
        //
        const int first = V->get_member_data(UCS_string(UTF8_string("E0")))
                        ? 0 : 1;
        int last = first;
        for (;; ++last)
            {
              UCS_string member(UTF8_string("E"));
              member << last;
              if (!V->get_member_data(member))   break;
              entries.push_back(&struct_struct(*V,
                                               UTF8_string(member).c_str()));
            }
        --last;

        if (last - first + 1 != V->get_member_count())
           {
             MORE_ERROR() << "55 ⎕CR B: " << names[n] << " has members"
                          << " other than E" << first << " ... E" << last;
             DOMAIN_ERROR;
           }
      }

   // the first entry may be an immediate execution line (E0 of )DUMP).
   // It is not pushed, but replaces the statement that calls 55 ⎕CR once
   // the entries above it are pushed (see restore_pending_line()), so that
   // the rest of the line (e.g. 2× of 2×FOO 3) is executed when they
   // return. Other entries must not be immediate execution lines.
   //
   loop(e, entries.size())
      {
        const cValue & exec = struct_struct(*entries[e], "executable");
        if (struct_string(exec, "parse_mode") ==
            UCS_string(UTF8_string("STATEMENT_LIST")))
           {
             if (e)
                {
                  MORE_ERROR() << "55 ⎕CR B: only the first )SI entry can be"
                                  " one of immediate execution";
                  DOMAIN_ERROR;
                }
           }
      }

   // check and push the entries, the oldest first. A failure pops the
   // entries already pushed.
   //
size_t pushed = 0;
SI_restore * line = 0;   // the immediate execution line (if any)
   try
      {
        const Executable * caller = 0;
        std::vector< std::pair<APL_Integer, const DerivedFunctionCache *> >
             below;   // the original levels and caches of pushed entries
        std::vector<const Executable *> below_execs;
        loop(e, entries.size())
           {
             if (e == 0 && struct_string(struct_struct(*entries[0],
                                                       "executable"),
                                         "parse_mode") ==
                           UCS_string(UTF8_string("STATEMENT_LIST")))
                {
                  // a line alone (e.g. a failed 1÷0) is the top entry
                  line = new SI_restore;
                  prepare_SI_entry(*line, *entries[0], entries.size() == 1, 0);
                  caller = line->exec;
                  below.push_back(std::make_pair(line->level,
                                                 &line->fun_oper_cache));
                  below_execs.push_back(line->exec);
                  continue;
                }

             SI_restore R;
             R.below = below;
             R.below_execs = below_execs;
             prepare_SI_entry(R, *entries[e], size_t(e) == entries.size() - 1,
                              caller);
             push_SI_entry(R);
             caller = R.exec;
             below.push_back(std::make_pair(R.level,
                                &Workspace::SI_top()->fun_oper_cache));
             below_execs.push_back(R.exec);
             ++pushed;
           }
      }
   catch (...)
      {
        while (pushed--)   Workspace::pop_SI(LOC);
        delete line;
        throw;
      }

   // the top entry throws its error when it is run (StateIndicator::run()),
   // and then the line (if any) replaces the statement that calls 55 ⎕CR
   //
   // A line alone replaces the statement that calls 55 ⎕CR when that
   // statement runs next (i.e. right after it has returned TOK_SI_PUSHED
   // below), and then throws its error.
   //
   delete pending_line;   // (should not happen)
   pending_line = line;
   pending_line_si = line ? const_cast<StateIndicator *>(caller) : 0;
   Workspace::SI_top()->rethrow_error = true;
   return Token(TOK_SI_PUSHED);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::prepare_SI_entry(SI_restore & R, const cValue & V, bool top,
                          const Executable * caller)
{
   R.level = struct_int(V, "level");

const cValue & executable = struct_struct(V, "executable");
const UCS_string parse_mode = struct_string(executable, "parse_mode");
   if (parse_mode == UCS_string(UTF8_string("EXECUTE")))
      prepare_execute(R, executable);
   else if (parse_mode == UCS_string(UTF8_string("FUNCTION")))
      prepare_function(R, executable, caller);
   else if (parse_mode == UCS_string(UTF8_string("STATEMENT_LIST")))
      prepare_statements(R, executable);
   else
      {
        MORE_ERROR() << "55 ⎕CR B: only )SI entries of defined functions,"
                        " lambdas, ⍎, and immediate execution can be restored";
        DOMAIN_ERROR;
      }

   // the program counter
   //
const APL_Integer pc = struct_int(V, "PC");
   if (pc < 0 || size_t(pc) > R.exec->get_body().size() ||
       (R.ufun && !R.ufun->is_lambda() &&   // see XML read_SI_entry()
        !R.ufun->is_valid_line(R.ufun->get_line(Prefix_PC(pc)))))
      {
        MORE_ERROR() << "55 ⎕CR B: bad PC=" << pc;
        DOMAIN_ERROR;
      }
   R.PC = Prefix_PC(pc);

   prepare_rest(R, V, top, caller);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::prepare_execute(SI_restore & R, const cValue & executable)
{
   // a new ⍎ of the same text (see XML_Loading_Archive::read_SI_Execute())
   //
const UCS_string text = struct_string(executable, "text");
ExecuteList * exec = ExecuteList::fix(text, LOC);
   if (exec == 0)
      {
        MORE_ERROR() << "55 ⎕CR B: ⍎" << text << " cannot be parsed";
        DOMAIN_ERROR;
      }
   R.exec = exec;
   R.owns_exec = true;

   if (!(exec->get_text(0) == text))
      {
        MORE_ERROR() << "55 ⎕CR B: ⍎" << text << " was changed";
        DOMAIN_ERROR;
      }

   check_body(R, executable);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::check_body(SI_restore & R, const cValue & executable)
{
   if (!executable.get_member_data(UCS_string(UTF8_string("body"))))
      return;   // e.g. made before 54 ⎕CR stored the body

const cValue & old_body = struct_struct(executable, "body");
Token_string & body = const_cast<Token_string &>(R.exec->get_body());

   // a multi-line literal of an immediate execution line is not in its
   // text: StatementList::fix() has replaced the TOK_MARKER for it by the
   // value, which is in the old body.
   //
   loop(b, body.size())
      {
        if (body[b].get_tag() != TOK_MARKER)   continue;

        char name[20];
        SPRINTF(name, "B%d", int(b + 1));
        const cValue * T = old_body.get_member_data(
                                    UCS_string(UTF8_string(name)))
                         ? &struct_struct(old_body, name) : 0;
        if (T == 0 || struct_int(*T, "tag") != TOK_APL_VALUE1 ||
            !T->get_member_data(UCS_string(UTF8_string("value"))))
           break;   // the comparison below fails

        Value_P literal = CLONE(struct_value(*T, "value").get(), LOC);
        body[b].copy(Token_loc(Token(TOK_APL_VALUE1, literal),
                               body[b].get_PC()), LOC);
      }

Value_P new_body = body_value(*R.exec);
   if (!Bif_F12_EQUIV::do_eval_AB(old_body, *new_body))
      {
        MORE_ERROR() << "55 ⎕CR B: the body of "
                     << (R.exec->get_parse_mode() == PM_EXECUTE ? "⍎" : "")
                     << R.exec->get_text(0) << " has changed (e.g. by a"
                        " different version of GNU APL)";
        DOMAIN_ERROR;
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::prepare_statements(SI_restore & R, const cValue & executable)
{
   // a new statement list of the same text (see XML_Loading_Archive::
   // read_SI_entry())
   //
const UCS_string text = struct_string(executable, "text");
StatementList * exec = StatementList::fix(text, Value_P(), LOC);
   if (exec == 0)
      {
        MORE_ERROR() << "55 ⎕CR B: " << text << " cannot be parsed";
        DOMAIN_ERROR;
      }
   R.exec = exec;
   R.owns_exec = true;

   if (!(exec->get_text(0) == text))
      {
        MORE_ERROR() << "55 ⎕CR B: " << text << " was changed";
        DOMAIN_ERROR;
      }

   check_body(R, executable);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::prepare_function(SI_restore & R, const cValue & executable,
                          const Executable * caller)
{
   // the function of the entry must be the one in the workspace. An
   // anonymous lambda is the one in the body of the caller (e.g. {÷⍵} in
   // Z←{÷⍵} B), or else (e.g. called from immediate execution) a new one
   // that is owned by the )SI entry (like in XML_Loading_Archive).
   //
const cValue & F = struct_struct(executable, "function");
cFunction_P fun = find_lambda(F, caller);
   if (fun == 0)   fun = find_lambda_below(F, R);
   if (fun == 0 && struct_string(F, "kind") ==
                   UCS_string(UTF8_string("lambda")))
      {
        UserFunction * lambda = new_lambda(F);
        R.owns_lambda = true;
        fun = lambda;
      }
   else if (fun == 0)   fun = struct_function(F, 0, 0);

   R.ufun = fun->get_func_ufun();
   R.exec = R.ufun;
   if (R.ufun == 0 || fun != R.ufun)
      {
        MORE_ERROR() << "55 ⎕CR B: the )SI entry is not one of a defined"
                        " function";
        DOMAIN_ERROR;
      }

   // a macro (e.g. of F¨) has no text in 54 ⎕CR: it is identified by its
   // number, and it cannot be changed
   //
   if (R.ufun->is_macro())   return;

   {
     // the indentation of the lines may differ, e.g. after )DUMP and )LOAD
     // of a function with lines indented by more than one blank
     //
     Value_P text = struct_value(executable, "text");
     if (!same_lines(*text, *text_lines(R.ufun->canonical(false)), true))
        {
          MORE_ERROR() << "55 ⎕CR B: function " << R.ufun->get_name()
                       << " was changed";
          DOMAIN_ERROR;
        }
   }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::prepare_rest(SI_restore & R, const cValue & V, bool top,
                      const Executable * caller)
{
   // what is not supported (yet)
   //
   // (owns_lambda is not restored as such: a new lambda is owned by the
   // entry, see above)
   //
   if (struct_int(V, "safe_execution_depth"))
      {
        // an error in safe execution (e.g. of ⎕EA) unwinds the )SI up to
        // the entry that has started it, so such an entry is never
        // suspended, but running (e.g. 54 ⎕CR in ⎕EA)
        //
        MORE_ERROR() << "55 ⎕CR B: )SI entries in safe execution (e.g. of"
                        " ⎕EA) are not suspended and cannot be restored";
        DOMAIN_ERROR;
      }

   // the derived functions F1, F2, ... of the entry, the oldest first, since
   // a derived function may refer to an older one (e.g. F¨¨ to F¨). They
   // come before the locals and the tokens, which may refer to them.
   //
   {
     const cValue & cache = struct_struct(V, "fun_oper_cache");
     const ShapeItem count = cache.get_member_count();
     loop(d, count)
        {
          char name[20];
          SPRINTF(name, "F%d", int(d + 1));
          build_derived(R, struct_struct(cache, name), d + 1);
        }
   }
   R.EB_B_failure = struct_string(V, "EB_B_failure");
   R.void_on_orphan_branch = struct_int(V, "void_on_orphan_branch") != 0;

   // the error. The top entry must have one (which suspends it again)
   //
   {
     const cValue & E = struct_struct(V, "error");
     const APL_Integer code = struct_int(E, "code");
     switch(code)
        {
#define err_def(c, _txt, _maj, _min) case E_ ## c:
#include "Error.def"
               break;
          default:
               MORE_ERROR() << "55 ⎕CR B: bad error code " << code;
               DOMAIN_ERROR;
        }

     if (top && code == E_NO_ERROR)
        {
          MORE_ERROR() << "55 ⎕CR B: the last )SI entry was not interrupted"
                          " by an error";
          DOMAIN_ERROR;
        }

     new (&R.error) Error(ErrorCode(code), LOC);
     R.error.set_error_line_1(
                 UTF8_string(struct_string(E, "error_line_1")).c_str());
     R.error.set_error_line_2(struct_string(E, "error_line_2"),
                              struct_int(E, "left_caret"),
                              struct_int(E, "right_caret"));
     R.error.set_show_locked(struct_int(E, "show_locked") != 0);
   }

   // the local names, in the order of UserFunction::eval_XXX() (none for ⍎)
   //
   if (R.ufun)
   {
     const UserFunction_header & header = R.ufun->get_header();
     std::vector<Symbol *> syms;
     if (header.Z())    syms.push_back(header.Z());
     if (header.A())    syms.push_back(header.A());
     if (header.LO())   syms.push_back(header.LO());
     if (header.RO())   syms.push_back(header.RO());
     if (header.X())    syms.push_back(header.X());
     if (header.B())    syms.push_back(header.B());
     loop(l, header.local_var_count())
         syms.push_back(const_cast<Symbol *>(header.get_local_var(l)));

     // the members L1, L2, ... of locals (see locals_value()), by name
     //
     const cValue & locals = struct_struct(V, "locals");
     std::vector<Value_P> items;
     for (int l = 1;; ++l)
         {
           char member[20];
           SPRINTF(member, "L%d", l);
           const Cell * data =
                 locals.get_member_data(UCS_string(UTF8_string(member)));
           if (data == 0)   break;
           Value_P item = data->try_pointer_value();
           if (!item || !item->is_member())
              {
                MORE_ERROR() << "55 ⎕CR B: bad local " << member;
                DOMAIN_ERROR;
              }
           items.push_back(item);
         }

     if (items.size() != size_t(locals.get_member_count()) ||
         items.size() != syms.size())
        {
          MORE_ERROR() << "55 ⎕CR B: bad number of local names";
          DOMAIN_ERROR;
        }

     loop(s, syms.size())
        {
          SI_restore::Local local = { syms[s], 0, Value_P(), 0, false,
                                      false };
          Value_P item = items[s];
          if (!item || !item->is_member() ||
              !(struct_string(*item, "name") == syms[s]->get_name()))
             {
               MORE_ERROR() << "55 ⎕CR B: no local " << syms[s]->get_name();
               DOMAIN_ERROR;
             }

          local.name_class = struct_int(*item, "name_class");
          switch(local.name_class)
             {
               case 0: break;   // unused name
               case 2: local.value = CLONE(struct_value(*item, "value").get(),
                                           LOC);
                       break;
               case 3:
               case 4: {
                         // e.g. an anonymous lambda operand ⍶ of a lambda
                         // operator, which is in the body of the caller,
                         // or else a new one (owned by the local name)
                         //
                         const cValue & LF = struct_struct(*item, "value");
                         local.function = local_function(LF, *syms[s]);
                         if (local.function)   // fixed from its text
                            {
                              local.owns_fun = true;
                              break;
                            }
                         local.function = find_lambda(LF, caller);
                         if (!local.function)   // e.g. a local L←{...}
                            local.function = find_lambda(LF, R.exec);
                         if (!local.function)   // passed on, e.g. by a macro
                            local.function = find_lambda_below(LF, R);
                         if (!local.function && struct_string(LF, "kind") ==
                             UCS_string(UTF8_string("lambda")))
                            {
                              local.function = new_lambda(LF);
                              local.owns_lambda = true;
                            }
                         else if (!local.function)
                            local.function = struct_function(LF, 0, &R);
                       }
                       break;
               default: MORE_ERROR() << "55 ⎕CR B: local "
                                     << syms[s]->get_name()
                                     << " has bad name_class "
                                     << local.name_class;
                        DOMAIN_ERROR;
             }
          R.locals.push_back(local);
        }
   }

   // the parser state (see also XML_Loading_Archive::read_Parser())
   //
   {
     const cValue & P = struct_struct(V, "current_stack");
     const APL_Integer ass_state  = struct_int(P, "assign_state");
     const APL_Integer action     = struct_int(P, "action");
     if (ass_state < ASS_none || ass_state > ASS_unknown ||
         action < RA_CONTINUE || action > RA_FIXME)
        {
          MORE_ERROR() << "55 ⎕CR B: bad parser state";
          DOMAIN_ERROR;
        }
     R.assign_state = Assign_state(ass_state);
     R.action       = R_action(action);
     R.lookahead_PC = Prefix_PC(struct_int(P, "lookahead_PC"));
     R.prefix_len   = struct_int(P, "prefix_len");

     if (P.get_member_data(UCS_string(UTF8_string("restart_PC"))))
        {
          const APL_Integer restart_PC = struct_int(P, "restart_PC");
          const Token_string & body = R.exec->get_body();
          if (restart_PC < 0 || size_t(restart_PC) >= body.size() ||
              (restart_PC > 0 && body[restart_PC - 1].get_Class() != TC_END))
             {
               MORE_ERROR() << "55 ⎕CR B: bad restart_PC=" << restart_PC;
               DOMAIN_ERROR;
             }
          R.restart_PC = Prefix_PC(restart_PC);
        }

     // the tokens T1, T2, ... (see prefix_value())
     //
     const cValue & tokens = struct_struct(P, "tokens");
     const ShapeItem token_count = tokens.get_member_count();
     if (token_count >= Prefix::MAX_CONTENT_1)
        {
          MORE_ERROR() << "55 ⎕CR B: too many tokens";
          DOMAIN_ERROR;
        }
     loop(t, token_count)
        {
          char name[20];
          SPRINTF(name, "T%d", int(t + 1));
          R.tokens.push_back(struct_token(struct_struct(tokens, name), R));
        }

     R.saved_MISC.copy(struct_token(struct_struct(P, "saved_MISC"), R),
                       LOC);
     if (R.saved_MISC.get_ValueType() == TV_INDEX)   // see read_Parser()
        {
          MORE_ERROR() << "55 ⎕CR B: bad saved_MISC";
          DOMAIN_ERROR;
        }
   }

   // an entry that has called the next entry waits for its result. The
   // last entry may wait too if the entries that it has called were not
   // suspendable and were removed by their error (e.g. the macro of
   // '0' ⎕EB 'FOO 1'); it has failed (see above) in any case.
   //
const bool waits = R.tokens.size() &&
                   R.tokens.back().get_tag() == TOK_SI_PUSHED;
   if (!top && !waits)
      {
        MORE_ERROR() << "55 ⎕CR B: an )SI entry (but the last) has not called"
                        " a function";
        DOMAIN_ERROR;
      }
}
//────────────────────────────────────────────────────────────────────────────
cFunction_P
Quad_CR::local_function(const cValue & LF, Symbol & sym)
{
   // LF (made by function_value()) is a defined function in the local name
   // sym of the entry being restored (e.g. made by ⎕FX in that function)
   // if it has a text and is at the level that pushing sym will create.
   // Create it from its text (UserFunction::fix() binds it to the top of
   // its symbol, so sym is pushed temporarily).
   //
   if (struct_string(LF, "kind") != UCS_string(UTF8_string("defined")) ||
       !LF.get_member_data(UCS_string(UTF8_string("text")))            ||
       !(struct_string(LF, "name") == sym.get_name())                  ||
       struct_int(LF, "symbol_level") != sym.value_stack_size())
      return 0;

Value_P text = struct_value(LF, "text");
UCS_string fun_text;
   loop(l, text->element_count())
      {
        Cell cache;
        Value_P line = text->get_cravel(l, cache).try_pointer_value();
        if (!line || !line->is_char_string())
           {
             MORE_ERROR() << "55 ⎕CR B: bad text of local function "
                          << sym.get_name();
             DOMAIN_ERROR;
           }
        if (l)   fun_text << UNI_LF;
        fun_text << UCS_string(*line);
      }

   sym.push();
int err_line = 0;
UserFunction * ufun = UserFunction::fix(fun_text, err_line, false, LOC,
                                        UTF8_string("55 ⎕CR"), true);
const bool bound = ufun && sym.get_NC() == NC_FUNCTION &&
                   sym.get_function() == ufun;
   sym.pop();

   if (!bound)
      {
        delete ufun;
        MORE_ERROR() << "55 ⎕CR B: the local function " << sym.get_name()
                     << " cannot be defined";
        DOMAIN_ERROR;
      }

   if (!same_lines(*text, *text_lines(ufun->canonical(false)), true))
      {
        delete ufun;
        MORE_ERROR() << "55 ⎕CR B: the text of the local function "
                     << sym.get_name() << " has changed";
        DOMAIN_ERROR;
      }

   return ufun;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::push_SI_entry(SI_restore & R)
{
   // like UserFunction::eval_XXX(), but with the values of the local names
   // that they had when the entry was interrupted, and continuing at R.PC.
   //
   Workspace::push_SI(R.exec, LOC);
StateIndicator & si = *Workspace::SI_top();
   R.owns_exec = false;   // a new ⍎ is now owned by si (see ~StateIndicator())


   // a new lambda is now owned by si (and released by ~StateIndicator())
   //
   if (R.owns_lambda)
      {
        si.set_owns_lambda();
        R.owns_lambda = false;
      }

   loop(l, R.locals.size())
      {
        SI_restore::Local & local = R.locals[l];
        Symbol & sym = *local.sym;
        if (local.name_class == 2)
           {
             if (Avec::is_quad(sym.get_name()[0]))   // e.g. ⎕IO
                {
                  sym.push();
                  sym.assign(local.value, true, LOC);
                }
             else
                {
                  sym.push_value(local.value);
                }
           }
        else if (local.function)
           {
             sym.push_function(local.function);

             // a new lambda is now owned by sym (and released by pop())
             //
             if (local.owns_lambda)
                {
                  sym.set_top_owns_lambda();
                  local.owns_lambda = false;
                }

             // an existing lambda in a local name or in Z (e.g. L←{...} in
             // the function) is released by pop_local() when the function
             // returns: take a reference, like assign_named_lambda() does.
             // (Not for operands, which pop() releases without one.)
             //
             else if (R.ufun && local.function->is_lambda())
                {
                  const UserFunction_header & header = R.ufun->get_header();
                  bool popped_local = &sym == header.Z();
                  loop(v, header.local_var_count())
                      if (&sym == header.get_local_var(v))
                         popped_local = true;
                  if (popped_local)
                     const_cast<UserFunction *>(
                                local.function->get_func_ufun())
                         ->increment_refcount(LOC, "55 ⎕CR local λ");
                }

             // a function fixed from its text is now owned by sym (and
             // freed by pop_local(), like one made by ⎕FX)
             //
             local.owns_fun = false;
           }
        else   sym.push();
      }

   // labels
   //
   if (R.ufun)
      {
        const UserFunction_header & header = R.ufun->get_header();
        loop(l, header.get_label_count())
            header.get_label(l).sym->push_label(header.get_label(l).line);
      }

   restore_parser(si, R);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::restore_parser(StateIndicator & si, SI_restore & R)
{
   // the parser (see also XML_Loading_Archive::read_Parser())
   //
Prefix & parser = si.current_stack;
   parser.goto_PC(R.PC);   // resets si.fun_oper_cache

   // the derived functions (the tokens and locals of R point to them),
   // after goto_PC() which would clear them
   //
   si.fun_oper_cache.swap(R.fun_oper_cache);
   parser.set_assign_state(R.assign_state);
   parser.action = R.action;
   parser.set_lookahead_PC(R.lookahead_PC);
   parser.prefix_len = R.prefix_len;
   parser.restart_PC = R.restart_PC;
   loop(t, R.tokens.size())
      {
        parser.push(R.tokens[t]);
        if (R.tokens[t].get_ValueType() == TV_INDEX)   // now owned by parser
           const_cast<Token_loc &>(R.tokens[t])
                                 .copy(Token_loc(Token(), Function_PC_0), LOC);
      }
   parser.saved_MISC.copy(R.saved_MISC, LOC);

   StateIndicator::get_error(&si) = R.error;
   si.set_EB_B_failure(R.EB_B_failure);
   if (R.void_on_orphan_branch)   si.set_void_on_orphan_branch();
}
//────────────────────────────────────────────────────────────────────────────
Quad_CR::SI_restore * Quad_CR::pending_line = 0;
StateIndicator * Quad_CR::pending_line_si = 0;

void
Quad_CR::restore_pending_line()
{
   if (pending_line == 0)   return;

SI_restore * R = pending_line;
StateIndicator * si = pending_line_si;
   pending_line = 0;
   pending_line_si = 0;

   // si must still be on the )SI (it is the caller of the entries that
   // 55 ⎕CR has pushed)
   //
bool found = false;
   for (const StateIndicator * s = Workspace::SI_top(); s; s = s->get_parent())
       if (s == si)   { found = true;   break; }

   if (!found || si->get_parse_mode() != PM_STATEMENT_LIST)
      {
        delete R;
        return;
      }

   // the statement that has called 55 ⎕CR is done (it waits for the result
   // of the entries that 55 ⎕CR has pushed, which now go to the restored
   // line instead). Replace its statements by those of the restored line.
   // The parser refers to the body of its executable, so it is re-created.
   //
   si->current_stack.clean_up();
   si->fun_oper_cache.reset();
   si->current_stack.~Prefix();
   delete si->executable;
   si->executable = R->exec;
   R->owns_exec = false;   // now owned by si (see ~StateIndicator())
   new (&si->current_stack) Prefix(*si, R->exec->get_body());

   restore_parser(*si, *R);
   delete R;
}
//────────────────────────────────────────────────────────────────────────────
cFunction_P
Quad_CR::find_lambda(const cValue & F, const Executable * body)
{
   if (body == 0 ||
       struct_string(F, "kind") != UCS_string(UTF8_string("lambda")))
      return 0;

   // see also XML_Loading_Archive::find_lambda()
   //
const UCS_string name = struct_string(F, "name");
Value_P text = struct_value(F, "text");
const Token_string & tokens = body->get_body();
   loop(b, tokens.size())
      {
        const Token & tok = tokens[b];
        if (tok.get_ValueType() != TV_FUN)   continue;
        cFunction_P fun = tok.get_function();
        const UserFunction * ufun = fun ? fun->get_func_ufun() : 0;
        if (ufun == 0 || !ufun->is_lambda() || ufun->is_macro() ||
            fun != ufun || !(ufun->get_name() == name))   continue;

        if (same_lines(*text, *text_lines(ufun->canonical(false))))
           return fun;
      }

   return 0;
}
//────────────────────────────────────────────────────────────────────────────
cFunction_P
Quad_CR::find_lambda_below(const cValue & F, const SI_restore & R)
{
   // the anonymous lambda F in the body of an entry below R, the youngest
   // first (e.g. an operand ⍶ that a macro has passed on)
   //
   for (size_t b = R.below_execs.size(); b > 0; --b)
       {
         if (cFunction_P lambda = find_lambda(F, R.below_execs[b - 1]))
            return lambda;
       }
   return 0;
}
//────────────────────────────────────────────────────────────────────────────
UserFunction *
Quad_CR::new_lambda(const cValue & F)
{
   // see also XML_Loading_Archive::read_lambda()
   //
const UCS_string name = struct_string(F, "name");
Value_P text = struct_value(F, "text");

   // the number of the lambda, e.g. 1 for λ1
   //
Lambda_number lambda_num = LAMBDA_NUM_0;
   if (name.size() > 1 && name[0] == UNI_LAMBDA)
      {
        int num = 0;
        for (ShapeItem n = 1; n < name.ssize(); ++n)
            {
              if (name[n] < '0' || name[n] > '9')   { num = 0;   break; }
              num = 10*num + (name[n] - '0');
            }
        lambda_num = Lambda_number(num);
      }

UCS_string lambda;
   loop(l, text->element_count())
      {
        Cell cache;
        Value_P line = text->get_cravel(l, cache).try_pointer_value();
        if (!line || !line->is_char_string())
           {
             MORE_ERROR() << "55 ⎕CR B: bad text of lambda " << name;
             DOMAIN_ERROR;
           }
        if (l)   lambda << UNI_LF;
        lambda << UCS_string(*line);
      }

Symbol dummy(ID_No_ID);
UserFunction * ufun = UserFunction::fix_lambda(dummy, lambda, lambda_num);
   if (ufun == 0)
      {
        MORE_ERROR() << "55 ⎕CR B: the lambda " << name
                     << " cannot be defined";
        DOMAIN_ERROR;
      }
   ufun->increment_refcount(LOC, "55 ⎕CR λ");

   if (!same_lines(*text, *text_lines(ufun->canonical(false))))
      {
        ufun->decrement_refcount(LOC);
        MORE_ERROR() << "55 ⎕CR B: the lambda " << name
                     << " was changed";
        DOMAIN_ERROR;
      }

   return ufun;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CR::build_derived(SI_restore & R, const cValue & D, int index)
{
   // see also XML_Loading_Archive::instantiate_derived_functions()
   //
   if (struct_string(D, "kind") != UCS_string(UTF8_string("derived")))
      {
        MORE_ERROR() << "55 ⎕CR B: F" << index
                     << " of fun_oper_cache is not a derived function";
        DOMAIN_ERROR;
      }

   // the operator (e.g. ¨ or a defined operator) and the operands, which
   // are functions (possibly older derived functions of the same entry),
   // or values (e.g. the 0 in F⍤0)
   //
cFunction_P OPER = struct_function(struct_struct(D, "OPER"), R.exec, &R);

Token tok_LO;
Token tok_RO;
bool has_LO = false;
bool has_RO = false;
   if (D.get_member_data(UCS_string(UTF8_string("LO_value"))))
      {
        new (&tok_LO) Token(TOK_APL_VALUE1,
                            CLONE(struct_value(D, "LO_value").get(), LOC));
        has_LO = true;
      }
   else if (D.get_member_data(UCS_string(UTF8_string("LO"))))
      {
        new (&tok_LO) Token(TOK_FUN2,
                            struct_function(struct_struct(D, "LO"),
                                            R.exec, &R));
        has_LO = true;
      }

   if (D.get_member_data(UCS_string(UTF8_string("RO_value"))))
      {
        new (&tok_RO) Token(TOK_APL_VALUE1,
                            CLONE(struct_value(D, "RO_value").get(), LOC));
        has_RO = true;
      }
   else if (D.get_member_data(UCS_string(UTF8_string("RO"))))
      {
        new (&tok_RO) Token(TOK_FUN2,
                            struct_function(struct_struct(D, "RO"),
                                            R.exec, &R));
        has_RO = true;
      }

Value_P X;
   if (D.get_member_data(UCS_string(UTF8_string("AXIS"))))
      X = CLONE(struct_value(D, "AXIS").get(), LOC);

   R.fun_oper_cache.get(has_LO ? &tok_LO : 0, OPER, has_RO ? &tok_RO : 0,
                        X, LOC);
}
//────────────────────────────────────────────────────────────────────────────
cFunction_P
Quad_CR::find_derived(const cValue & D, const SI_restore & R)
{
   // D was made by function_value(): F<index> of the fun_oper_cache of the
   // )SI entry at level owner_level (when 54 ⎕CR was made)
   //
   if (!D.get_member_data(UCS_string(UTF8_string("owner_level"))))
      {
        MORE_ERROR() << "55 ⎕CR B: a derived function that is not in the"
                        " fun_oper_cache of an )SI entry cannot be restored";
        DOMAIN_ERROR;
      }

const APL_Integer owner = struct_int(D, "owner_level");
const APL_Integer index = struct_int(D, "index");

const DerivedFunctionCache * cache = 0;
   if (owner == R.level)   cache = &R.fun_oper_cache;
   else
      {
        loop(b, R.below.size())
            if (R.below[b].first == owner)   cache = R.below[b].second;
      }

   if (cache == 0)
      {
        MORE_ERROR() << "55 ⎕CR B: a derived function of the )SI entry at"
                        " level " << owner << ", which is not restored";
        DOMAIN_ERROR;
      }

   if (index < 1 || size_t(index) > cache->size())
      {
        MORE_ERROR() << "55 ⎕CR B: bad derived function F" << index
                     << " of the )SI entry at level " << owner;
        DOMAIN_ERROR;
      }

   return &(*cache)[index - 1];
}
//────────────────────────────────────────────────────────────────────────────
cFunction_P
Quad_CR::struct_function(const cValue & F, const Executable * body,
                         const SI_restore * R)
{
const UCS_string kind = struct_string(F, "kind");

   if (kind == UCS_string(UTF8_string("macro")))
      {
        const APL_Integer num = struct_int(F, "macro_num");
        if (num > Macro::MAC_NONE && num < Macro::MAC_COUNT)
           {
             if (const Macro * macro =
                    Macro::get_macro(Macro::Macro_num(num)))   return macro;
           }
        MORE_ERROR() << "55 ⎕CR B: bad macro number " << num;
        DOMAIN_ERROR;
      }

   if (kind == UCS_string(UTF8_string("derived")))
      {
        if (R)   return find_derived(F, *R);
        MORE_ERROR() << "55 ⎕CR B: a derived function cannot be restored"
                        " here";
        DOMAIN_ERROR;
      }

   if (cFunction_P lambda = find_lambda(F, body))   return lambda;
   if (R)
      {
        if (cFunction_P lambda = find_lambda_below(F, *R))   return lambda;
      }

   if (kind == UCS_string(UTF8_string("primitive")))
      {
        const APL_Integer id = struct_int(F, "id");
        if (cFunction_P fun = ID::get_system_function(Id(id)))   return fun;
        MORE_ERROR() << "55 ⎕CR B: bad function id " << id;
        DOMAIN_ERROR;
      }

   if (kind == UCS_string(UTF8_string("defined")))
      {
        const UCS_string name = struct_string(F, "name");
        const APL_Integer level = struct_int(F, "symbol_level");
        Symbol * sym = name.size() && !Avec::is_quad(name[0])
                     ? Workspace::lookup_existing_symbol(name) : 0;
        if (sym && level >= 0 && level < sym->value_stack_size())
           {
             const ValueStackItem & vsi = (*sym)[level];
             if (vsi.get_NC() == NC_FUNCTION || vsi.get_NC() == NC_OPERATOR)
                return vsi.get_function();
           }

        MORE_ERROR() << "55 ⎕CR B: no function " << name
                     << " at symbol level " << level;
        DOMAIN_ERROR;
      }

   if (kind == UCS_string(UTF8_string("lambda")))
      {
        MORE_ERROR() << "55 ⎕CR B: the anonymous lambda "
                     << struct_string(F, "name") << " cannot be restored here";
        DOMAIN_ERROR;
      }

   if (kind == UCS_string(UTF8_string("native")))
      {
        const UCS_string name = struct_string(F, "name");
        const APL_Integer level = struct_int(F, "symbol_level");
        Symbol * sym = name.size() && !Avec::is_quad(name[0])
                     ? Workspace::lookup_existing_symbol(name) : 0;
        if (sym && level >= 0 && level < sym->value_stack_size())
           {
             const ValueStackItem & vsi = (*sym)[level];
             if ((vsi.get_NC() == NC_FUNCTION || vsi.get_NC() == NC_OPERATOR)
                 && vsi.get_function()->is_native())
                return vsi.get_function();
           }

        MORE_ERROR() << "55 ⎕CR B: no native function " << name
                     << " at symbol level " << level;
        DOMAIN_ERROR;
      }

   MORE_ERROR() << "55 ⎕CR B: functions of kind " << kind
                << " cannot be restored (yet)";
   DOMAIN_ERROR;
}
//────────────────────────────────────────────────────────────────────────────
bool
Quad_CR::same_lines(const cValue & A, const cValue & B, bool trim)
{
   // A and B are nested vectors of lines (see text_lines()). If trim is
   // true then leading and trailing blanks of the lines are ignored.
   //
   if (A.element_count() != B.element_count())   return false;
   loop(l, A.element_count())
       {
         Cell cache_a, cache_b;
         Value_P a = A.get_cravel(l, cache_a).try_pointer_value();
         Value_P b = B.get_cravel(l, cache_b).try_pointer_value();
         if (!a || !b || !a->is_char_string() || !b->is_char_string())
            return false;
         UCS_string line_a(*a);
         UCS_string line_b(*b);
         if (trim)
            {
              line_a.remove_leading_and_trailing_whitespaces();
              line_b.remove_leading_and_trailing_whitespaces();
            }
         if (!(line_a == line_b))   return false;
       }
   return true;
}
//────────────────────────────────────────────────────────────────────────────
Token_loc
Quad_CR::struct_token(const cValue & T, const SI_restore & R)
{
const Executable * body = R.exec;

   // see also XML_Loading_Archive::read_Token()
   //
   // a negative PC is Function_PC_invalid, e.g. of an unused saved_MISC
   // (and not 0 like in read_Token(), so that 54 ⎕CR shows it unchanged)
   //
APL_Integer pc = struct_int(T, "PC");
   if (pc < 0)   pc = Function_PC_invalid;

const TokenTag tag = TokenTag(struct_int(T, "tag"));
Token tok;

   switch(TokenValueType(int(tag) & int(TV_MASK)))
      {
        case TV_NONE:
             new (&tok) Token(tag);
             break;

        case TV_CHAR:
             {
               Value_P val = struct_value(T, "value");
               if (!val->is_scalar() || !val->is_character_cell(0))
                  DOMAIN_ERROR;
               new (&tok) Token(tag, val->get_char_value(0));
             }
             break;

        case TV_INT:
             new (&tok) Token(tag, int64_t(struct_int(T, "value")));
             break;

        case TV_FLT:
             {
               Value_P val = struct_value(T, "value");
               if (!val->is_scalar() || !val->is_real_cell(0))  DOMAIN_ERROR;
               Cell cache;
               new (&tok) Token(tag, val->get_cfirst(cache).get_real_value());
             }
             break;

        case TV_CPX:
             {
               Value_P val = struct_value(T, "value");
               if (!val->is_numeric_scalar())   DOMAIN_ERROR;
               Cell cache;
               const Cell & cell = val->get_cfirst(cache);
               new (&tok) Token(tag, cell.get_real_value(),
                                     cell.get_imag_value());
             }
             break;

        case TV_SYM:
             {
               const UCS_string name = struct_string(T, "symbol");
               Symbol * sym = 0;
               if (name.size() && !Avec::is_digit(name[0]))
                  sym = Avec::is_quad(name[0])
                      ? Workspace::lookup_existing_symbol(name)
                      : Workspace::lookup_symbol(name);
               if (sym == 0)
                  {
                    MORE_ERROR() << "55 ⎕CR B: bad symbol " << name;
                    DOMAIN_ERROR;
                  }
               new (&tok) Token(tag, sym);
             }
             break;

        case TV_LIN:
             new (&tok) Token(tag, Function_Line(struct_int(T, "line")));
             break;

        case TV_VAL:
             new (&tok) Token(tag, CLONE(struct_value(T, "value").get(), LOC));
             break;

        case TV_INDEX:
             {
               Value_P items  = struct_value(T, "index");
               Value_P elided = struct_value(T, "elided");
               const ShapeItem rank = items->element_count();
               if (rank > MAX_RANK || elided->element_count() != rank)
                  {
                    MORE_ERROR() << "55 ⎕CR B: bad index";
                    DOMAIN_ERROR;
                  }

               Assign_state astate = ASS_none;
               if (T.get_member_data(UCS_string(UTF8_string("index_assign"))))
                  {
                    const APL_Integer ass = struct_int(T, "index_assign");
                    if (ass >= ASS_none && ass <= ASS_unknown)
                       astate = Assign_state(ass);
                  }

               IndexExpr * idx = new IndexExpr(astate, LOC);
               loop(r, rank)
                   {
                     Cell cache_e, cache_i;
                     if (elided->get_cravel(r, cache_e).get_near_int())
                        {
                          idx->add_index(Value_P());
                        }
                     else
                        {
                          Value_P item;
                          const Cell & cell_i = items->get_cravel(r, cache_i);
                          if (Value_P sub = cell_i.try_pointer_value())
                             {
                               item = CLONE(sub.get(), LOC);
                             }
                          else   // simple scalar index
                             {
                               item = Value_P(LOC);
                               item->next_ravel_Cell(cell_i);
                               item->check_value(LOC);
                             }
                          idx->add_index(item);
                        }
                   }
               new (&tok) Token(tag, *idx);

               // a complete index of rank 1 becomes the (axis) value of tok,
               // which does not keep idx (see read_Token())
               //
               if (tok.get_ValueType() != TV_INDEX)   delete idx;
             }
             break;

        case TV_FUN:
             new (&tok) Token(tag,
                              struct_function(struct_struct(T, "function"),
                                              body, &R));
             break;

        default:
             MORE_ERROR() << "55 ⎕CR B: bad token tag " << APL_Integer(tag);
             DOMAIN_ERROR;
      }

   return Token_loc(tok, Function_PC(pc));
}
//────────────────────────────────────────────────────────────────────────────
const Cell &
Quad_CR::struct_member(const cValue & S, const char * name)
{
const UTF8_string name_utf(name);
const Cell * cell = S.is_member() ? S.get_member_data(UCS_string(name_utf))
                                  : 0;
   if (cell == 0)
      {
        MORE_ERROR() << "55 ⎕CR B: missing member " << name;
        DOMAIN_ERROR;
      }
   return *cell;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_CR::struct_value(const cValue & S, const char * name)
{
const Cell & cell = struct_member(S, name);
   if (Value_P val = cell.try_pointer_value())   return val;

   // a simple scalar
   //
Value_P Z(LOC);
   Z->next_ravel_Cell(cell);
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
APL_Integer
Quad_CR::struct_int(const cValue & S, const char * name)
{
const Cell & cell = struct_member(S, name);
   if (!cell.is_near_int())
      {
        MORE_ERROR() << "55 ⎕CR B: member " << name << " is not an integer";
        DOMAIN_ERROR;
      }
   return cell.get_near_int();
}
//────────────────────────────────────────────────────────────────────────────
UCS_string
Quad_CR::struct_string(const cValue & S, const char * name)
{
Value_P val = struct_value(S, name);
   if (val->element_count() == 0)   return UCS_string();
   if (!val->is_char_string() && !val->is_char_scalar())
      {
        MORE_ERROR() << "55 ⎕CR B: member " << name << " is not a string";
        DOMAIN_ERROR;
      }
   return UCS_string(*val);
}
//────────────────────────────────────────────────────────────────────────────
const cValue &
Quad_CR::struct_struct(const cValue & S, const char * name)
{
const Cell & cell = struct_member(S, name);
const Value_P val = cell.try_pointer_value();
   if (!val || !val->is_member())
      {
        MORE_ERROR() << "55 ⎕CR B: member " << name
                     << " is not a structured value";
        DOMAIN_ERROR;
      }
   return *val;   // owned by S
}
//════════════════════════════════════════════════════════════════════════════

