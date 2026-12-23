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

#include <stdint.h>
#include <stdlib.h>
#include <sys/time.h>

// FreeBSD 8.x lacks utmpx.h
#ifdef HAVE_UTMPX_H
# include <utmpx.h>           // for ⎕UL
#endif

#include "Bif_F12_FORMAT.hh"
#include "Bif_F1_EXECUTE.hh"
#include "CDR.hh"
#include "CharCell.hh"
#include "Command.hh"
#include "Common.hh"
#include "FloatCell.hh"
#include "IndexExpr.hh"
#include "IntCell.hh"
#include "LineInput.hh"
#include "Output.hh"
#include "Parallel.hh"
#include "PointerCell.hh"
#include "Prefix.hh"
#include "ProcessorID.hh"
#include "StateIndicator.hh"
#include "SystemVariable.hh"
#include "UserFunction.hh"
#include "UserPreferences.hh"
#include "Value.hh"
#include "Workspace.hh"

#include "Workspace.icc"

UCS_string Quad_QUOTE::buffer;

// Bugs28 #6: a shipped default of 0 (no limit) means runaway recursion
// (e.g. L←{L ⍵} ⋄ L 1) only stops via std::bad_alloc once memory is
// already exhausted (around 1.2 million SI frames observed) -- and the
// bad_alloc recovery path (Workspace::immediate_execution()) itself
// needs to allocate to report WS FULL, so with that many frames still
// held it typically throws bad_alloc again, ending in std::terminate
// or a corrupted heap rather than a clean WS FULL. A generous but
// bounded default lets the already-reliable LIMIT_ERROR_SIDEPTH check
// in Workspace::push_SI() stop the recursion at a normal (non-OOM)
// depth instead, well before memory pressure is even a concern for any
// realistic recursive program; users needing deeper recursion can still
// raise or clear ⎕SYL[1;2] explicitly.
ShapeItem Quad_SYL::si_depth_limit = 100000;
ShapeItem Quad_SYL::si_depth_limit_cleared = 0;
ShapeItem Quad_SYL::si_depth_backstop = 0;
ShapeItem Quad_SYL::value_count_limit = 0;
ShapeItem Quad_SYL::ravel_count_limit = 0;
ShapeItem Quad_SYL::print_length_limit = 0;
ShapeItem Quad_SYL::pack_min_length = cfg_PACKED_MINIMUM_LENGTH_WANTED;

Unicode Quad_AV::qav[Avec::MAX_AV];

//════════════════════════════════════════════════════════════════════════════
ostream &
SystemVariable::print(ostream & out) const
{
   return out << get_Id();
}
//────────────────────────────────────────────────────────────────────────────
void
SystemVariable::assign(Value_P B, bool clone, const char * loc)
{
   CERR << "SystemVariable::assign() not (yet) implemented for "
        << get_Id() << endl;
   FIXME;
}
//────────────────────────────────────────────────────────────────────────────
void
SystemVariable::assign_indexed(const cValue * X, Value_P B)
{
   // Every system variable reaching this base-class fallback (i.e. not
   // overriding assign_indexed() itself) is a scalar, so indexed
   // assignment is always invalid the same way X[1]←10 is for an
   // ordinary scalar variable X.
   //
   RANK_ERROR;
}
//────────────────────────────────────────────────────────────────────────────
void
SystemVariable::get_attributes(int mode, Value & Z) const
{
   switch(mode)
      {
        case 1: // valences (always 1 0 0 for variables)
                Z.next_ravel_1();
                Z.next_ravel_0();
                Z.next_ravel_0();
                break;

        case 2: // creation time (always 7⍴0 for variables)
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                break;

        case 3: // execution properties (always 4⍴0 for variables)
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                Z.next_ravel_0();
                break;

        case 4: {
                  Value_P val = get_apl_value();
                  const CDR_type cdr_type = val->get_CDR_type();
                  const ShapeItem brutto = val->total_CDR_size_brutto(cdr_type);
                  const ShapeItem data = val->CDR_data_size(cdr_type);

                  Z.next_ravel_Int(brutto);
                  Z.next_ravel_Int(data);
                }
                break;

        default:  Assert(0 && "bad mode");
      }

}
//════════════════════════════════════════════════════════════════════════════
Quad_AI::Quad_AI()
   : RO_SystemVariable(ID_Quad_AI),
     session_start(now()),
     user_wait(0)
{
   Symbol::assign(get_apl_value(), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_AI::get_apl_value() const
{
const int total_ms = (now() - session_start)/1000;
const int user_ms  = user_wait/1000;

Value_P Z(5, LOC);
   Z->next_ravel_Int(ProcessorID::get_own_ID());
   Z->next_ravel_Int(total_ms - user_ms);
   Z->next_ravel_Int(total_ms);
   Z->next_ravel_Int(user_ms);
   Z->next_ravel_Int(Command::get_APL_expression_count());

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_ARG::Quad_ARG()
   : RO_SystemVariable(ID_Quad_ARG)
{
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_ARG::get_apl_value() const
{
const ShapeItem argc = UserPreferences::uprefs.expanded_args.size();

Value_P Z(argc, LOC);
   loop(a, argc)
      {
        const char * arg = UserPreferences::uprefs.expanded_args[a];
        UTF8_string utf(arg);
        UCS_string ucs(utf);
        Value_P sub(ucs, LOC);
        Z->next_ravel_Pointer(sub.get());
      }

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_AV::Quad_AV()
   : RO_SystemVariable(ID_Quad_AV)
{
   Assert1(Avec::MAX_AV == 256);

Value_P AV(Avec::MAX_AV, LOC);

   // Avec::character_table is sorted by ascending Unicodes, while ⎕AV
   // is not. We construct qav (which is sorted by ⎕AV position) from
   // Avec::character_table and assign it to ⎕AV.
   //
   loop(cti, Avec::MAX_AV)
       {
         const int av_pos = Avec::get_av_pos(Avec::CHT_Index(cti));
         const Unicode uni = Avec::unicode(Avec::CHT_Index(cti));

         qav[av_pos] = uni;   // remember unicode for indexed_at()
       }

   loop(av, Avec::MAX_AV)  AV->next_ravel_Char(qav[av]);

   AV->check_value(LOC);

   Symbol::assign(AV, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Unicode
Quad_AV::indexed_at(uint32_t pos)
{
   if (pos < Avec::MAX_AV)   return qav[pos];
   return UNI_AV_MAX;
}
//════════════════════════════════════════════════════════════════════════════
Quad_CT::Quad_CT()
   : SystemVariable(ID_Quad_CT)
{
   Symbol::assign(FloatScalar(DEFAULT_Quad_CT, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_CT::assign(Value_P B, bool clone, const char * loc)
{
   if (!B->is_scalar_or_len1_vector())
      {
        if (B->get_rank() > 1)   RANK_ERROR;
        else                         LENGTH_ERROR;
      }

Cell cache;
const Cell & cell = B->get_cfirst(cache);
   if (!cell.is_numeric())             DOMAIN_ERROR;
   if (cell.get_imag_value() != 0.0)   DOMAIN_ERROR;

APL_Float val = cell.get_real_value();
   if (val < 0.0)     DOMAIN_ERROR;

   // APL2 "discourages" the use of ⎕CT > 1E¯9.
   // We round down to MAX_Quad_CT (= 1E¯9) instead.
   //
   if (val > MAX_Quad_CT)
      {
        Symbol::assign(FloatScalar(MAX_Quad_CT, LOC), false, LOC);
      }
   else
      {
        Symbol::assign(B, clone, LOC);
      }
}
//════════════════════════════════════════════════════════════════════════════
/// return true if the SI has a function frame (then ⎕EM and ⎕ET are local
/// to that frame and do not see the top-level error)
static bool
in_function_frame()
{
   for (const StateIndicator * si = Workspace::SI_top(); si;
        si = si->get_parent())
       {
         if (si->get_parse_mode() == PM_FUNCTION)   return true;
       }
   return false;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_EM::get_apl_value() const
{
const Error * err = 0;

   for (StateIndicator * si = Workspace::SI_top(); si; si = si->get_parent())
       {
         if (StateIndicator::get_error(si).get_error_code() != E_NO_ERROR)
            {
              err = &StateIndicator::get_error(si);
              break;
            }
         if (si->get_parse_mode() == PM_FUNCTION)   break;
       }

   // a parse error with an empty SI (Bugs38 #70)
   if (err == 0 && !in_function_frame() &&
       StateIndicator::top_level_error.get_error_code() != E_NO_ERROR)
      err = &StateIndicator::top_level_error;

   if (err == 0)   // no SI entry with non-zero error code
      {
        // return 3 0⍴' '
        //
        Shape sh(ShapeItem(3), ShapeItem(0));
        Value_P Z(sh, LOC);
        Z->set_proto_Spc();
        Z->check_value(LOC);
        return Z;
      }

PrintBuffer pb;
   pb.append_ucs(err->get_error_line_1());
   pb.append_ucs(err->get_error_line_2());
   pb.append_ucs(err->get_error_line_3());
   pb.pad_to_spaces();   // replace pad char by spaces
Value_P Z(pb, LOC);
   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_ET::get_apl_value() const
{
Value_P Z(2, LOC);
ErrorCode ec = E_NO_ERROR;

   for (StateIndicator * si = Workspace::SI_top(); si; si = si->get_parent())
       {
         ec = StateIndicator::get_error(si).get_error_code();
         if (ec != E_NO_ERROR)
            {
              Z->next_ravel_Int(Error::error_major(ec));
              Z->next_ravel_Int(Error::error_minor(ec));
              goto done;
            }

         if (si->get_parse_mode() == PM_FUNCTION)   break;
       }

   // a parse error with an empty SI (Bugs38 #70)
   ec = in_function_frame() ? E_NO_ERROR
                            : StateIndicator::top_level_error.get_error_code();
   Z->next_ravel_Int(Error::error_major(ec));
   Z->next_ravel_Int(Error::error_minor(ec));

done:
   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_FC::Quad_FC() : SystemVariable(ID_Quad_FC)
{
Value_P Z(6, LOC);
   Z->next_ravel_Char(UNI_FULLSTOP);
   Z->next_ravel_Char(UNI_COMMA);
   Z->next_ravel_Char(UNI_ASTERISK);
   Z->next_ravel_Char(UNI_0);
   Z->next_ravel_Char(UNI_UNDERSCORE);
   Z->next_ravel_Char(UNI_OVERBAR);
   Z->check_value(LOC);

   Symbol::assign(Z, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_FC::push()
{
   Symbol::push();

Value_P QFC(6, LOC);
   QFC->next_ravel_Char(UNI_FULLSTOP);
   QFC->next_ravel_Char(UNI_COMMA);
   QFC->next_ravel_Char(UNI_ASTERISK);
   QFC->next_ravel_Char(UNI_0);
   QFC->next_ravel_Char(UNI_UNDERSCORE);
   QFC->next_ravel_Char(UNI_OVERBAR);
   QFC->check_value(LOC);

   Symbol::assign(QFC, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_FC::assign(Value_P B, bool clone, const char * loc)
{
   if (!B->is_scalar_or_vector())   RANK_ERROR;

ShapeItem value_len = B->element_count();
   if (value_len > 6)   value_len = 6;

   loop(c, value_len)
       if (!B->is_character_cell(c))   DOMAIN_ERROR;

   // new value is correct. 
   //
Unicode fc[6] = { UNI_FULLSTOP, UNI_COMMA,      UNI_ASTERISK,
                  UNI_0,        UNI_UNDERSCORE, UNI_OVERBAR };

   loop(c, 6)   if (c < value_len)
         fc[c] = B->get_char_value(c);

   // 0123456789,. are forbidden for ⎕FC[4 + ⎕IO]
   //
   if (Bif_F12_FORMAT::is_control_char(fc[4]))
      fc[4] = UNI_SPACE;

UCS_string ucs(fc, 6);
Value_P new_val(ucs, LOC);
   Symbol::assign(new_val, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_FC::assign_indexed(const cValue * X, Value_P B)
{
   // X is 0 for the elided-index form ⎕FC[]←B, which is a whole-value
   // assignment (same as ⎕FC←B), not an indexed one.
   if (X == 0)   { assign(B, true, LOC);   return; }

   // we don't do scalar extension but require indices to match the value.
   //
ShapeItem ec = X->element_count();
   if (ec != B->element_count())   INDEX_ERROR;

   // ignore extra values.
   //
   if (ec > 6)   ec = 6;

const APL_Integer qio = Workspace::get_IO();
Unicode fc[6];
   {
     Value_P old = get_apl_value();
     loop(e, 6)   fc[e] = old->get_char_value(e);
   }

   loop(e, ec)
      {
        const APL_Integer idx = Cell::minus_IO(X->get_near_int(e), qio);
        // an out-of-range index used to be silently ignored here, unlike
        // a REFERENCE to the same index (⎕FC[7], say), which already
        // correctly gives INDEX ERROR -- an assignment must be at least
        // as strict as a read (Blake McBride, Bugs28 #73).
        //
        if (idx < 0 || idx > 5)   INDEX_ERROR;

        fc[idx] = B->get_char_value(e);
      }

   // 0123456789,. are forbidden for ⎕FC[4 + ⎕IO]
   //
   if (Bif_F12_FORMAT::is_control_char(fc[4]))
      fc[4] = UNI_SPACE;

UCS_string ucs(fc, 6);
Value_P new_val(ucs, LOC);
   Symbol::assign(new_val, false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
void
Quad_FC::assign_indexed(const IndexExpr & IX, Value_P B)
{
   if (!IX.is_axis())   INDEX_ERROR;

   // at this point we have a one dimensional index. It it were non-empty,
   // then assign_indexed(Value) would have been called instead. Therefore
   // IX must be an elided index (like in ⎕FC[] ← B)
   //
   Assert1(!IX.values[0]);
   assign(B, true, LOC);   // ⎕FC[]←value
}
//════════════════════════════════════════════════════════════════════════════
Quad_IO::Quad_IO()
   : SystemVariable(ID_Quad_IO)
{
   Symbol::assign(IntScalar(1, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_IO::assign(Value_P B, bool clone, const char * loc)
{
   if (!B->is_scalar_or_len1_vector())
      {
        if (B->get_rank() > 1)   RANK_ERROR;
        else                         LENGTH_ERROR;
      }

   if (B->get_near_bool(0))
      Symbol::assign(IntScalar(1, LOC), false, LOC);
   else
      Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_L::Quad_L()
 : NL_SystemVariable(ID_Quad_L)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_L::assign(Value_P B, bool clone, const char * loc)
{
   // the same )SI entry as get_apl_value(): the newest failed entry, which
   // may also be an immediate execution line or a ⍎ (and not a suspended
   // function below them)
   //
StateIndicator * si = Workspace::SI_top_error(true);
   if (si == 0)   return;

   // ignore assignments if error was SYNTAX ERROR or VALUE ERROR
   //
   if (StateIndicator::get_error(si).is_syntax_or_value_error())   return;

   si->set_L(B);
}
//════════════════════════════════════════════════════════════════════════════
bool
SystemVariable::lrx_assign_ignored(char which)
{
   // the same conditions as in Quad_L::assign() (Bugs38 #115), and also
   // StateIndicator::set_L(), set_R(), and set_X(), which do nothing if the
   // failed function has no left argument (or axis), Bugs39 #95
   //
StateIndicator * si = Workspace::SI_top_error(true);
   if (si == 0)   return true;
   if (StateIndicator::get_error(si).is_syntax_or_value_error())   return true;
   return !si->has_LRX(which);
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_L::get_apl_value() const
{

   if (StateIndicator * si = Workspace::SI_top_error(true))
      {
        UCS_string function;
        Value_P ret = si->get_L(function);
        if (!ret)
           {
             if (function.size())
                MORE_ERROR() << "⎕L: no left argument of function "
                             << function;
             else
                MORE_ERROR() << "⎕L: no function";
             VALUE_ERROR;
           }

        return  ret;
      }

   MORE_ERROR() << "⎕L: no )SI line with a matching error";
   VALUE_ERROR;
}
//════════════════════════════════════════════════════════════════════════════
Quad_Operand::Quad_Operand(Id id, bool _right)
 : NL_SystemVariable(id),
   right(_right)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_Operand::assign(Value_P B, bool clone, const char * loc)
{
   // the same )SI entry as get_apl_value() (and as ⎕L, ⎕R, and ⎕X)
   //
StateIndicator * si = Workspace::SI_top_error(true);
   if (si == 0)   return;

   // ignore assignments if error was SYNTAX ERROR or VALUE ERROR
   //
   if (StateIndicator::get_error(si).is_syntax_or_value_error())   return;

   si->set_operand(right, B);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_Operand::get_apl_value() const
{
const char * quad = right ? "⎕RO" : "⎕LO";
   if (StateIndicator * si = Workspace::SI_top_error(true))
      {
        UCS_string function;
        bool monadic_op = false;
        const Token operand = si->get_operand(right, function, monadic_op);
        if (operand.is_apl_val())   return operand.get_apl_val();
        if (operand.is_function())
           return Value_P(operand.get_function()->get_name(), LOC);

        if (monadic_op)
           MORE_ERROR() << quad << ": no right operand of " << function;
        else if (function.size())
           MORE_ERROR() << quad << ": no " << (right ? "right" : "left")
                        << " operand of function " << function;
        else
           MORE_ERROR() << quad << ": no function";
        VALUE_ERROR;
      }

   MORE_ERROR() << quad << ": no )SI line with a matching error";
   VALUE_ERROR;
}
//════════════════════════════════════════════════════════════════════════════
Quad_LC::Quad_LC()
   : RO_SystemVariable(ID_Quad_LC)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_LC::get_apl_value() const
{

   // count how many function elements Quad-LC has...
   //
int len = 0;
   for (StateIndicator * si = Workspace::SI_top();
        si; si = si->get_parent())
       {
         if (si->get_parse_mode() == PM_FUNCTION)   ++len;
       }

Value_P Z(len, LOC);

   for (StateIndicator * si = Workspace::SI_top();
        si; si = si->get_parent())
       {
         if (si->get_parse_mode() == PM_FUNCTION)
            Z->next_ravel_Int(si->get_line());
       }

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_LX::Quad_LX()
   : NL_SystemVariable(ID_Quad_LX)
{
   Symbol::assign(Str0(LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_LX::assign(Value_P B, bool clone, const char * loc)
{
   if (B->get_rank() > 1)      RANK_ERROR;
   if (!B->is_char_string())   DOMAIN_ERROR;

   Symbol::assign(B, clone, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_LX::assign_indexed(const cValue * X, Value_P B)
{
   // X is 0 for the elided-index form ⎕LX[]←B, which is a whole-value
   // assignment (same as ⎕LX←B), not an indexed one.
   if (X == 0)   { assign(B, true, LOC);   return; }

   if (!B->is_char_string())   DOMAIN_ERROR;

   // we don't do scalar extension but require indices to match the value.
   //
const ShapeItem ec = X->element_count();
   if (ec != B->element_count())   INDEX_ERROR;

const APL_Integer qio = Workspace::get_IO();
Value_P old = get_apl_value();
const ShapeItem len = old->element_count();
UCS_string lx(*old);

   loop(e, ec)
      {
        const APL_Integer idx = Cell::minus_IO(X->get_near_int(e), qio);
        // Bugs28 #100(a): ⎕LX[idx]←B was silently ignored (empty inline
        // body); an out-of-range idx must be rejected just like it is
        // for a plain reference (⎕LX[idx]), matching the ⎕FC/⎕PS/⎕SYL
        // indexed-assignment fixes above (Bugs28 #73 et al).
        //
        if (idx < 0 || idx >= len)   INDEX_ERROR;

        lx[idx] = B->get_char_value(e);
      }

Value_P new_val(lx, LOC);
   Symbol::assign(new_val, false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_PP::Quad_PP()
   : SystemVariable(ID_Quad_PP)
{
Value_P Qpp = IntScalar(DEFAULT_Quad_PP, LOC);
   Symbol::assign(Qpp, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PP::assign(Value_P B, bool clone, const char * loc)
{
// a scalar or a one-item vector, like ⎕IO and ⎕CT (Bugs37 #78)
   if (B->get_rank() > 1)   RANK_ERROR;
APL_Integer pp = B->get_sole_integer();
   if (pp < MIN_Quad_PP)   DOMAIN_ERROR;
   if (pp > MAX_Quad_PP)   pp = MAX_Quad_PP;

   Symbol::assign(IntScalar(pp, LOC), false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_PR::Quad_PR()
   : SystemVariable(ID_Quad_PR)
{
   Symbol::assign(CharScalar(UNI_SPACE, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PR::assign(Value_P B, bool clone, const char * loc)
{
   if (B->get_rank() > 1)   // LRM: scalar or vector (Bugs38 #116)
      {
        MORE_ERROR() << "⎕PR←B: B must be a scalar or vector; ⍴⍴B is "
                     << B->get_rank();
        RANK_ERROR;
      }

UCS_string ucs = B->get_UCS_ravel();

   if (ucs.size() > 1)   LENGTH_ERROR;

   Symbol::assign(B, clone, LOC);
}
//════════════════════════════════════════════════════════════════════════════
// ⎕PS is a session variable that survives )CLEAR and )LOAD (both items:
// ⎕PS[2] lives in Command::boxing_format, ⎕PS[1] here). Bugs37 #60.
bool Quad_PS::print_quotients = false;

Quad_PS::Quad_PS()
   : SystemVariable(ID_Quad_PS),
     style(Command::boxing_format)
{
Value_P Z(2, LOC);
   Z->next_ravel_Int(print_quotients);
   Z->next_ravel_Int(style);
   Z->check_value(LOC);
   Symbol::assign(Z, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PS::assign(Value_P B, bool clone, const char * loc)
{
APL_Integer B_quot  = 0;
APL_Integer B_style = 0;

   if (B->get_rank() > 1)        RANK_ERROR;

   if (B->element_count() < 1)   LENGTH_ERROR;
   if (B->element_count() > 2)   LENGTH_ERROR;

   if (B->element_count() == 1)
      {
        // for compatibility with old workspaces
        //
        B_style = B->get_near_int(0);
      }
   else
      {
        // only in ⎕PS←quot style is B[1] the quot flag (Bugs37 #33)
        //
        if (!B->is_near_bool(0))
           {
             MORE_ERROR() << "Bad quot in ⎕PS←quot style: quot is not"
                             " near bool";
             DOMAIN_ERROR;
           }
        B_quot  = B->get_near_bool(0);
        B_style = B->get_near_int(1);
      }

   switch(B_style) // boxing format
      {
        case -29:
        case -25: case -24: case -23:
        case -22: case -21: case -20:
        case -9: case  -8: case  -7:
        case -4: case  -3: case  -2:
        case  0:
        case  2: case   3: case   4:
        case  7: case   8: case   9:
        case 20: case  21: case  22:
        case 23: case  24: case  25:
        case 29: break;   // OK

        default: MORE_ERROR() <<
                 "Invalid style in ⎕PS←quot style or ⎕PS←style:\n"
                 "style is not 0, N, or ¯N with N ϵ 2-4, 7-9, 20-25, or 29";
                  DOMAIN_ERROR;
      }

   // values in B are valid
   //
   Command::boxing_format = B_style;
   print_quotients = B_quot;
   style = B_style;

Value_P B2(2, LOC);
   B2->next_ravel_Int(B_quot);
   B2->next_ravel_Int(B_style);
   B2->check_value(LOC);

   Symbol::assign(B2, false, LOC);
   return;
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PS::set_style(int new_style)
{
   // new_style was validated by ]BOXING
   //
   Command::boxing_format = new_style;
   style = new_style;

Value_P Z(2, LOC);
   Z->next_ravel_Int(print_quotients);
   Z->next_ravel_Int(style);
   Z->check_value(LOC);
   Symbol::assign(Z, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PS::assign_indexed(const cValue * X, Value_P B)
{
   // X is 0 for the elided-index form ⎕PS[]←B: whole-value assignment.
   if (X == 0)   { assign(B, true, LOC);   return; }

   if (!(X->is_int_scalar() || X->is_int_vector()))   INDEX_ERROR;
   if (!(B->is_int_scalar() || B->is_int_vector()))   DOMAIN_ERROR;
   if (X->element_count() != B->element_count())      LENGTH_ERROR;

const ShapeItem ec = X->element_count();
const APL_Integer qio = Workspace::get_IO();

APL_Integer Z_quot = print_quotients;
APL_Integer Z_style = style;
   loop(e, ec)
      {
        const APL_Integer x = Cell::minus_IO(X->get_near_int(e), qio);
        const APL_Integer b = B->get_near_int(e);

        if (x == 0)   // display quotients
           {
             if (b < 0)   DOMAIN_ERROR;
             if (b > 1)   DOMAIN_ERROR;
             Z_quot = b;
           }
        else if (x == 1)   switch(b) // boxing format
           {
             case -29:
             case -25: case -24: case -23:
             case -22: case -21: case -20:
             case -9: case  -8: case  -7:
             case -4: case  -3: case  -2:
             case  0:
             case  2: case   3: case   4:
             case  7: case   8: case   9:
             case 20: case  21: case  22:
             case 23: case  24: case  25:
             case 29: Z_style = b;
                  break;
 
             default:
                  MORE_ERROR() <<
                       "Invalid print style (try 0, N, or ¯N with N ϵ 2-4, 7-9, "
                       "20-25, or 29)";
                  DOMAIN_ERROR;
           }
        else
           {
             INDEX_ERROR;
           }
      }

   // all items of X and B are valid. assign() (rather than Symbol::assign())
   // also updates print_quotients, style, and ]BOXING. Bugs37 #8.
   //
Value_P Z(2, LOC);
   Z->next_ravel_Int(Z_quot);
   Z->next_ravel_Int(Z_style);
   Z->check_value(LOC);
   assign(Z, false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_PW::Quad_PW()
   : SystemVariable(ID_Quad_PW)
{
int pw = UserPreferences::uprefs.initial_PW;

   // in cygwin it seems to be possible that ⎕PW is 0. Fix that here.
   //
   if (pw < MIN_Quad_PW || pw > MAX_Quad_PW)   pw = DEFAULT_Quad_PW;

   Symbol::assign(IntScalar(pw, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_PW::assign(Value_P B, bool clone, const char * loc)
{
// a scalar or a one-item vector, like ⎕IO and ⎕CT (Bugs37 #78)
   if (B->get_rank() > 1)   RANK_ERROR;
APL_Integer pw = B->get_sole_integer();

   // min. ⎕PW is 30. A smaller value used to be silently ignored
   // (⎕PW←29 / ⎕PW←5 left ⎕PW unchanged with no diagnostic at all),
   // unlike ⎕PP←0, which correctly raises DOMAIN_ERROR -- mirror that
   // same convention here instead. (APL2 raises LIMIT ERROR for this,
   // a distinct error class GNU APL does not define; DOMAIN_ERROR
   // matches how the sibling ⎕PP already reports its own out-of-range
   // case.) See Bugs27 #59(c).
   //
   if (pw < MIN_Quad_PW)   DOMAIN_ERROR;

   // max val is system specific. Clamp larger values, same as ⎕PP.
   if (pw > MAX_Quad_PW)   pw = MAX_Quad_PW;

   Symbol::assign(IntScalar(pw, LOC), false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_Quad::Quad_Quad()
 : SystemVariable(ID_Quad_Quad)
{
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_Quad::resolve_right(Token & token, const Token_loc & tl) const
{
   // write pending LF from  ⍞ (if any)
   Quad_QUOTE::done(true, LOC);

   COUT << UNI_Quad_Quad << ":" << endl;

bool eof = false;
UCS_string line;
   InputMux::get_line(LIM_Quad_Quad, Workspace::get_prompt(), line, eof,
                      LineHistory::quad_quad_history);

   line.remove_leading_and_trailing_whitespaces();

Token tok_exec(Bif_F1_EXECUTE::execute_statement(line));
   token.move_from(tok_exec, LOC);
}
//════════════════════════════════════════════════════════════════════════════
void
Quad_Quad::assign(Value_P B, bool clone, const char * loc)
{
   // ⎕←X is defined as identical to the default display of X (lrm
   // p.190) -- StateIndicator::statement_result(), the default-display
   // path, calls done(false, ...) (no forced LF, so text right after a
   // pending ⍞← continues on the same line); this explicit ⎕←X path
   // used to pass true here instead, breaking that equivalence (⍞←'a'
   // ⋄ ⎕←5 printed "a" and "5" on separate lines instead of "a5").
   // See Bugs27 #51.
   //
   Quad_QUOTE::done(false, LOC);

   // same display as the default display (print length limit), but never
   // boxed: ]BOXING affects only the display of statement results. ⎕←
   // was never meant to box its argument, and boxing it would change the
   // output of the many existing ⎕← in applications (Bugs37 #35).
   //
   StateIndicator::display_value(B, false);
}
//════════════════════════════════════════════════════════════════════════════
Quad_QUOTE::Quad_QUOTE()
 : SystemVariable(ID_QUOTE_Quad)
{
   // we assign a dummy value so that ⍞ is not undefined.
   //
Value_P dummy(UCS_ASCII_string(LOC), LOC);
   dummy->set_complete();
   Symbol::assign(dummy, false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_QUOTE::done(bool with_LF, const char * loc)
{
   Log(LOG_cork)
      CERR << "Quad_QUOTE::done(" << with_LF << ") called from " << loc
           << " , buffer = [" << buffer << "]" << endl;

   if (buffer.size())
      {
        if (with_LF)   COUT << endl;
        buffer.clear();
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_QUOTE::assign(Value_P B, bool clone, const char * loc)
{
   // ⍞ ← B. At this point we cannot know whether a another ⍞ ← B will
   // follow and we therefore we don't emit a trailing \n. The trailing \n
   // may be emitted later when Quad_QUOTE::done() above is called.
   //
   Log(LOG_cork)
      CERR << "Quad_QUOTE::assign() called, buffer = ["
           << buffer << "]" << endl;

PrintContext pctx(PR_QUOTE_Quad,         // ⍞ style
                  Workspace::get_PP(),   // user's choice
                  0);                    // no APL line folding

PrintBuffer pb(*B, pctx, /* print directly to COUT*/ 0);
   if (pb.get_row_count() > 1)  // multi line output: flush and restart corking
      {
        loop(y, pb.get_row_count())
           {
             done(true, LOC);
             buffer = pb.get_line(y).no_pad();
             COUT << buffer;
           }
      }
   else if (pb.get_row_count() > 0)   // one line output
      {
        COUT << pb.l1().no_pad() << flush;
        buffer << pb.l1();
      }
   else                               // empty output
      {
        // nothing to do
      }

   cout << flush;

   Log(LOG_cork)
      CERR << "Quad_QUOTE::assign() done, buffer = ["
           << buffer << "]" << endl;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_QUOTE::get_apl_value() const
{
   // Z ← ⍞.

   Log(LOG_cork)
      CERR << "Quad_QUOTE::get_apl_value() called, buffer = ["
           << buffer << "]" << endl;

   // InputMux::get_line() may call done() which calls buffer.clear().
   // We therefore save the prompt before calling InputMux::get_line().
   //
const UCS_string old_buffer = buffer.no_pad();

bool eof = false;
UCS_string line;
   InputMux::get_line(LIM_Quote_Quad, old_buffer, line, eof,
                      LineHistory::quote_quad_history);
   done(false, LOC);   // in case InputMux::get_line() has not called it

   if (InterruptContext::interrupt_is_raised())   INTERRUPT

   if (Workspace::get_PR().size() > 0)   // valid prompt replacement char
      {
        const Unicode qpr = Workspace::get_PR()[0];
        // replace the characters in line that were not changed with ⎕PR and
        // leave the characters after the first changed one unchanged.
        loop(i, line.size())
           {
             if (i >= old_buffer.ssize())     break;   // end of prompt
             if (old_buffer[i] != line[i])    break;   // changed prompt[i]
             line[i] = qpr;          // unchanged prompt[i]: replace with qpr
           }
      }

Value_P Z(line, LOC);
   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_R::Quad_R()
 : NL_SystemVariable(ID_Quad_R)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_R::assign(Value_P B, bool clone, const char * loc)
{
   // the same )SI entry as get_apl_value(): the newest failed entry, which
   // may also be an immediate execution line or a ⍎ (and not a suspended
   // function below them)
   //
StateIndicator * si = Workspace::SI_top_error(true);
   if (si == 0)   return;

   // ignore assignments if error was SYNTAX ERROR or VALUE ERROR
   //
   if (StateIndicator::get_error(si).is_syntax_or_value_error())   return;

   si->set_R(B);
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_R::get_apl_value() const
{

   if (StateIndicator * si = Workspace::SI_top_error(true))
      {
        UCS_string function;
        Value_P ret = si->get_R(function);
        if (!ret)
           {
             if (function.size())
                MORE_ERROR() <<"⎕R: no right argument of function "
                             << function;
             else
                MORE_ERROR() << "⎕R: no function";
             VALUE_ERROR;
           }

        return  ret;
      }

   MORE_ERROR() << "⎕R: no )SI line with a matching error";
   VALUE_ERROR;
}
//════════════════════════════════════════════════════════════════════════════
void
Quad_SYL::assign(Value_P B, bool clone, const char * loc)
{
   // Quad_SYL is mostly read-only, so we only allow assign_indexed() with
   // certain values.
   //
   if (B)   SYNTAX_ERROR;

   // this assign is called from the constructor in order to trigger the
   // creation of a symbol for Quad_SYL.
   //
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_SYL::assign_indexed(const cValue * X, Value_P B)
{
   // X is 0 for the elided-index form ⎕SYL[]←B: whole-value assignment.
   if (X == 0)   { assign(B, true, LOC);   return; }

   // try to assign ⎕SYL[X;2]
   //
   if (!(X->is_int_scalar() || X->is_int_vector()))   INDEX_ERROR;
   if (!(B->is_int_scalar() || B->is_int_vector()))   DOMAIN_ERROR;

   // a one-element B is scalar-extended (Bugs37 #77)
   //
const bool extend_B = B->element_count() == 1;
   if (!extend_B && X->element_count() != B->element_count())   LENGTH_ERROR;

const ShapeItem ec = X->element_count();
const APL_Integer qio = Workspace::get_IO();

   // check all indices before assigning any of them, so that e.g.
   // ⎕SYL[;2]←B does not assign some rows and then fail (Bugs37 #77)
   //
   loop(e, ec)
      {
        const APL_Integer x = Cell::minus_IO(X->get_near_int(e), qio);
        switch(x)
           {
             case SYL_SI_DEPTH_LIMIT:
             case SYL_VALUE_COUNT_LIMIT:
             case SYL_RAVEL_BYTES_LIMIT:
             case SYL_CURRENT_CORES:
             case SYL_PRINT_LIMIT:
             case SYL_WA_MARGIN:
             case SYL_WA_SCALE:
             case SYL_PACK_MIN_LENGTH:   continue;   // writable
             default:                    break;
           }

        MORE_ERROR() << "Bad ⎕SYL index " << (x + qio)
                     << " (not a writable limit)";
        INDEX_ERROR;
      }

   // the values are checked while assigning them. Restore the old limits
   // if one of them fails, so that ⎕SYL[X;2]←B assigns all or nothing
   // (Bugs38 #101).
   //
const ShapeItem   old_si_depth_limit     = si_depth_limit;
const ShapeItem   old_si_depth_cleared   = si_depth_limit_cleared;  // Bugs41 #11
const ShapeItem   old_si_depth_backstop  = si_depth_backstop;
const ShapeItem   old_value_count_limit  = value_count_limit;
const ShapeItem   old_ravel_count_limit  = ravel_count_limit;
const ShapeItem   old_print_length_limit = print_length_limit;
const ShapeItem   old_pack_min_length    = pack_min_length;
const int64_t     old_WA_margin          = Quad_WA::WA_margin;
const int         old_WA_scale           = Quad_WA::WA_scale;
#if PARALLEL_ENABLED
const CoreCount   old_core_count = Thread_context::get_active_core_count();
#endif

   try
      {
      loop(e, ec)
         {
           const APL_Integer x = Cell::minus_IO(X->get_near_int(e), qio);
           const APL_Integer b = B->get_near_int(extend_B ? 0 : e);

           if (x == SYL_SI_DEPTH_LIMIT)   // SI depth limit
              {
                const int depth = Workspace::SI_entry_count();
                if (b && (b < (depth + 4)))   // limit too low
                   {
                     MORE_ERROR() << "Bad SI depth limit " << b << " in ⎕SYL["
                                  << (x + qio) << ";" << (qio + 1)
                                  << "] (expecting 0 for no limit or at least "
                                  << (depth + 4) << ")";
                     DOMAIN_ERROR;
                   }
                si_depth_limit = b;
                si_depth_limit_cleared = 0;   // explicitly set (Bugs39 #17)
                si_depth_backstop = 0;
              }
           else if (x == SYL_VALUE_COUNT_LIMIT)   // value count limit
              {
                if (b && (b < APL_Integer(Value::value_count + 10)))    // too low
                   {
                     MORE_ERROR() << "Bad value count limit " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting 0 for no limit"
                                     " or at least "
                                  << (Value::value_count + 10) << ")";
                     DOMAIN_ERROR;
                   }
                value_count_limit = b;
              }
           else if (x == SYL_RAVEL_BYTES_LIMIT)   // ravel bytes limit
              {
                // ShapeItem, not int: limits ≥ 2⋆35 bytes wrapped (Bugs37 #49)
                // ShapeItem(sizeof()): b / sizeof(Cell) converted a negative b
                // to unsigned, and 1...23 bytes (0 cells) meant "no limit"
                // (Bugs38 #69)
                const ShapeItem cells = b / ShapeItem(sizeof(Cell));
                if (b < 0 || (b && !cells) ||
                    (cells && cells < APL_Integer(Value::total_ravel_count + 1000)))
                   {
                     MORE_ERROR() << "Bad ravel bytes limit " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting 0 for no limit"
                                     " or at least "
                                  << ((Value::total_ravel_count + 1000)
                                      * sizeof(Cell)) << ")";
                     DOMAIN_ERROR;
                   }

                ravel_count_limit = cells;
              }
           else if (x == SYL_CURRENT_CORES)   // number of cores
              {
   #if PARALLEL_ENABLED
                if (CPU_pool::change_core_count(CoreCount(b), false))
                   {
                     MORE_ERROR() << "Bad core count " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "]";
                     DOMAIN_ERROR;
                   }
   #else
                MORE_ERROR() << "⎕SYL[" << (x + qio) << ";" << (qio + 1)
                             << "] (cores used) cannot be changed because "
                                "PARALLEL_ENABLED was not ./configure'd";
                DOMAIN_ERROR;
   #endif
              }
           else if (x == SYL_PRINT_LIMIT)   // print length limit
              {
                // 0 means no limit, other values must be at least 1000
                //
                if (b < 0 || (b && b < 1000))
                   {
                     MORE_ERROR() << "Bad print length limit " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting 0 for no "
                                     "limit or at least 1000)";
                     DOMAIN_ERROR;
                   }
                print_length_limit = b;
              }
           else if (x == SYL_WA_MARGIN)   // ⎕WA safety margin
              {
                if (b < 1000000)
                   {
                     MORE_ERROR() << "Bad ⎕WA safety margin " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting at least"
                                     " 1000000 bytes)";
                     DOMAIN_ERROR;
                   }

                // a larger margin that makes the workspace full right away
                // would make every subsequent statement (including the
                // one lowering the margin again) a WS FULL. Bugs37 #5.
                // The new margin must leave room for the next statements,
                // not merely 0 cells (Bugs38 #5).
                //
                const int64_t old_margin = Quad_WA::WA_margin;
                Quad_WA::WA_margin = b;
                if (b > old_margin &&
                    Value::check_WS_FULL("⎕SYL", SYL_WA_RESERVE, LOC))
                   {
                     Quad_WA::WA_margin = old_margin;
                     MORE_ERROR() << "⎕WA safety margin " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] is too large (it"
                                     " leaves no free workspace memory)";
                     DOMAIN_ERROR;
                   }
              }
           else if (x == SYL_WA_SCALE)   // ⎕WA memory scale (45% - 200% %
              {
                if (b < 45 || b > 200)
                   {
                     MORE_ERROR() << "Bad ⎕WA memory scale " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting 45-200 %)";
                     DOMAIN_ERROR;
                   }

                // same as for SYL_WA_MARGIN above, but for a smaller scale
                //
                const int old_scale = Quad_WA::WA_scale;
                Quad_WA::WA_scale = b;
                if (b < old_scale &&
                    Value::check_WS_FULL("⎕SYL", SYL_WA_RESERVE, LOC))
                   {
                     Quad_WA::WA_scale = old_scale;
                     MORE_ERROR() << "⎕WA memory scale " << b
                                  << "% in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] is too small (it"
                                     " leaves no free workspace memory)";
                     DOMAIN_ERROR;
                   }
              }
           else if (x == SYL_PACK_MIN_LENGTH)   // min. element count for packed ravels
              {
                if (b < 1)
                   {
                     MORE_ERROR() << "Bad minimum packed length " << b
                                  << " in ⎕SYL[" << (x + qio) << ";"
                                  << (qio + 1) << "] (expecting at least 1)";
                     DOMAIN_ERROR;
                   }
                pack_min_length = b;
              }
           else
              {
                MORE_ERROR() << "Bad ⎕SYL index " << (x + qio)
                             << " (not a writable limit)";
                INDEX_ERROR;
              }
         }
      }
   catch (...)
      {
        si_depth_limit     = old_si_depth_limit;
        si_depth_limit_cleared = old_si_depth_cleared;   // Bugs41 #11
        si_depth_backstop  = old_si_depth_backstop;
        value_count_limit  = old_value_count_limit;
        ravel_count_limit  = old_ravel_count_limit;
        print_length_limit = old_print_length_limit;
        pack_min_length    = old_pack_min_length;
        Quad_WA::WA_margin = old_WA_margin;
        Quad_WA::WA_scale  = old_WA_scale;
#if PARALLEL_ENABLED
        if (Thread_context::get_active_core_count() != old_core_count)
           CPU_pool::change_core_count(old_core_count, false);
#endif
        throw;
      }
}
//════════════════════════════════════════════════════════════════════════════
void
Quad_SYL::assign_indexed(const IndexExpr & IDX, Value_P B)
{
   //  must be an array index of the form [something; 2]
   //
   if (IDX.get_rank() != 2)   RANK_ERROR;

   // The only point of getting X2 is to check that it is not elided
   // but quasi-scalar qio + 1
   //
const cValue * X2 = IDX.get_axis_value(1);
const APL_Integer qio = Workspace::get_IO();

   if (!X2)                                          INDEX_ERROR;
   if (X2->element_count() != 1)                     INDEX_ERROR;
   if (!X2->is_near_int(0))              INDEX_ERROR;
   if (X2->get_near_int(0) != qio + 1)   INDEX_ERROR;

   if (const cValue * X1 = IDX.get_axis_value(0))   // normal index
      {
        assign_indexed(X1, B);
      }
   else                                            // elided index: ⎕SYL[;2]←B
      {
        Value_P E1(SYL_MAX, LOC);
        loop(col, E1->element_count())
            {
              E1->next_ravel_Int(col + qio);
            }
        E1->check_value(LOC);
        assign_indexed(E1.get(), B);
      }
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_SYL::get_apl_value() const
{
const Shape sh(SYL_MAX, 2);
Value_P Z(sh, LOC);

#define syl2(n, e, v) syl1(n, e, v)
#define syl3(n, e, v) syl1(n, e, v)
#define syl1(n, _e, v) { const UTF8_string utf(n);              \
  Z->next_ravel_Pointer(Value_P(UCS_string(utf), LOC).get());   \
  Z->next_ravel_Int(v); }
#include "SystemLimits.def"

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_TC::Quad_TC()
   : RO_SystemVariable(ID_Quad_TC)
{
Value_P Z(3, LOC);
   Z->next_ravel_Char(UNI_BS);
   Z->next_ravel_Char(UNI_CR);
   Z->next_ravel_Char(UNI_LF);
   Z->check_value(LOC);

   Symbol::assign(Z, false, LOC);
}
//════════════════════════════════════════════════════════════════════════════
Quad_TS::Quad_TS()
   : RO_SystemVariable(ID_Quad_TS)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_TS::get_apl_value() const
{
const APL_time_us offset_us = 1000000 * Workspace::get_v_Quad_TZ().get_offset();
const YMDhmsu time(now() + offset_us);

Value_P Z(7, LOC);
   Z->next_ravel_Int(time.year);
   Z->next_ravel_Int(time.month);
   Z->next_ravel_Int(time.day);
   Z->next_ravel_Int(time.hour);
   Z->next_ravel_Int(time.minute);
   Z->next_ravel_Int(time.second);
   Z->next_ravel_Int(time.micro / 1000);

   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_TZ::Quad_TZ()
   : SystemVariable(ID_Quad_TZ)
{
   offset_seconds = compute_offset();

   // ⎕TZ is the offset in hours between GMT and local time
   //
   if (offset_seconds % 3600 == 0)   // full hour
      Symbol::assign(IntScalar(offset_seconds/3600, LOC), false, LOC);
   else
      Symbol::assign(FloatScalar(offset_seconds/3600.0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
int
Quad_TZ::compute_offset()
{
   // the GNU/Linux timezone variable conflicts with function timezone() on
   // other systems. timezone.tz_minuteswest in gettimeofday() does not
   // sound reliable either.
   // 
   // We compute localtime() and gmtime() and take the difference (hoping
   // that localtime() and gmtime() are more portable.
   // 

   // choose a reference point in time.
   //
const time_t ref = now()/1000000;

tm * local = localtime(&ref);
const int local_minutes = local->tm_min + 60*local->tm_hour;
const int local_days = local->tm_mday + 31*local->tm_mon + 12*31*local->tm_year;

tm * gmean = gmtime(&ref);
const int gm_minutes    = gmean->tm_min + 60*gmean->tm_hour;
const int gm_days = gmean->tm_mday + 31*gmean->tm_mon + 12*31*gmean->tm_year;
int diff_minutes = local_minutes - gm_minutes;

   if (local_days < gm_days)        diff_minutes -= 24*60;   // local < gmean
   else if (local_days > gm_days)   diff_minutes += 24*60;   // local > gmean

   return 60*diff_minutes;
}
//────────────────────────────────────────────────────────────────────────────
std::string
Quad_TZ::gmt_label(int64_t offset)
{
const char sign = offset < 0 ? '-' : '+';
const int64_t abs_offset = offset < 0 ? -offset : offset;
const int hours   = abs_offset / 3600;
const int minutes = (abs_offset % 3600) / 60;
char cc[40];
   if (minutes)   snprintf(cc, sizeof(cc), "(GMT%c%d:%02d)", sign, hours,
                           minutes);
   else           snprintf(cc, sizeof(cc), "(GMT%c%d)", sign, hours);
   return cc;
}
//────────────────────────────────────────────────────────────────────────────
ostream &
Quad_TZ::print_timestamp(ostream & out, APL_time_us when) const
{
const APL_time_us offset = get_offset();
const YMDhmsu time(when + 1000000*offset);

const std::string gmt = gmt_label(offset);

ostringstream os;
   os << setfill('0') << time.year  << "-"
      << setw(2)      << time.month << "-"
      << setw(2)      << time.day   << "  "
      << setw(2)      << time.hour  << ":"
      << setw(2)      << time.minute << ":"
      << setw(2)      << time.second << " "
      << setfill(' ') << left << setw(8) << gmt;

   return out << os.str();
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_TZ::assign(Value_P B, bool clone, const char * loc)
{
   // a scalar or a one-item vector, like ⎕IO and ⎕CT (Bugs37 #78)
   //
   if (!B->is_scalar_or_len1_vector())
      {
        if (B->get_rank() > 1)   RANK_ERROR;
        else                     LENGTH_ERROR;
      }

   // Bugs28 #100(k): an out-of-range offset used to be silently
   // ignored (⎕TZ←¯13 / ⎕TZ←1E20 left ⎕TZ unchanged with no
   // diagnostic at all) -- unlike a bad TYPE, which already correctly
   // falls through to DOMAIN_ERROR below. No real-world timezone lies
   // outside [-12 ... 14] hours (UTC-12 to Kiribati's UTC+14), so
   // there is no sensible value to clamp to the way ⎕PP/⎕PW clamp an
   // over-large request to the system's actual capacity; reject
   // instead, matching how every other out-of-range assignment in
   // this file is either clamped (with a real fallback value) or
   // rejected, never silently swallowed.

Cell cache;
const Cell & cell = B->get_cfirst(cache);
   if (cell.is_integer_cell())
      {
        const APL_Integer ival = cell.get_near_int();
        if (ival < -12 || ival > 14)
           {
             MORE_ERROR() << "⎕TZ←" << ival << ": expecting -12 ≤ ⎕TZ ≤ 14"
                             " (hours UTC offset)";
             DOMAIN_ERROR;
           }
        offset_seconds = ival*3600;
        Symbol::assign(B, clone, LOC);
        return;
      }

   if (cell.is_float_cell())
      {
        const double hours = cell.get_real_value();
        if (hours < -12.1 || hours > 14.1)
           {
             MORE_ERROR() << "⎕TZ←" << hours << ": expecting -12 ≤ ⎕TZ ≤ 14"
                             " (hours UTC offset)";
             DOMAIN_ERROR;
           }
        offset_seconds = int(lround(hours*3600));   // not 0.5+: ¯3.5 (Bugs35 #70)
        Symbol::assign(B, clone, LOC);
        return;
      }

   DOMAIN_ERROR;
}
//════════════════════════════════════════════════════════════════════════════
Quad_UL::Quad_UL()
   : RO_SystemVariable(ID_Quad_UL)
{
   Symbol::assign(get_apl_value(), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
Quad_UL::get_apl_value() const
{
int user_count = 0;

#ifdef USER_PROCESS
   setutxent();   // rewind utmp file

   for (;;)
       {
         utmpx * entry = getutxent();
         if (entry == 0)   break;   // end of  user accounting database

         if (entry->ut_type == USER_PROCESS)   ++user_count;
       }

   endutxent();   // close utmp file
#else
   user_count = 1;
#endif

Value_P Z(LOC);
   Z->next_ravel_Int(user_count);
   Z->check_value(LOC);
   return Z;
}
//════════════════════════════════════════════════════════════════════════════
Quad_X::Quad_X()
 : NL_SystemVariable(ID_Quad_X)
{
   Symbol::assign(IntScalar(0, LOC), false, LOC);
}
//────────────────────────────────────────────────────────────────────────────
void
Quad_X::assign(Value_P B, bool clone, const char * loc)
{
   // the same )SI entry as get_apl_value(): the newest failed entry, which
   // may also be an immediate execution line or a ⍎ (and not a suspended
   // function below them)
   //
StateIndicator * si = Workspace::SI_top_error(true);
   if (si == 0)   return;

   // ignore assignments if error was SYNTAX ERROR or VALUE ERROR
   //
   if (StateIndicator::get_error(si).is_syntax_or_value_error())   return;

   si->set_X(B);
}
//════════════════════════════════════════════════════════════════════════════
Value_P
Quad_X::get_apl_value() const
{
   if (StateIndicator * si = Workspace::SI_top_error(true))
      {
        UCS_string function;
        Value_P ret = si->get_X(function);
        if (!ret)
           {
             if (function.size())
                MORE_ERROR() << "⎕X: no axis argument of function "
                             << function;
             else
                MORE_ERROR() << "⎕X: no function";
             VALUE_ERROR;
           }

        return ret;
      }

   MORE_ERROR() << "⎕X: no )SI line with a matching error";
   VALUE_ERROR;
}
//════════════════════════════════════════════════════════════════════════════
