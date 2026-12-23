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

#include "Bif_F12_EQUIV.hh"
#include "Bif_OPER1_COMMUTE.hh"
#include "Bif_OPER1_EACH.hh"
#include "Bif_OPER1_REDUCE.hh"
#include "Bif_OPER1_SCAN.hh"
#include "Bif_OPER2_INNER.hh"
#include "Bif_OPER2_OUTER.hh"
#include "Bif_OPER2_POWER.hh"
#include "Bif_OPER2_RANK.hh"
#include "Common.hh"
#include "QuadFunction.hh"
#include "DerivedFunction.hh"
#include "Id.hh"
#include "Output.hh"
#include "PrintOperator.hh"
#include "StateIndicator.hh"
#include "Workspace.hh"

//════════════════════════════════════════════════════════════════════════════
Fun_selectivity
DerivedFunction::get_selectivity() const
{
   // Each (¨) forwards a selective-assignment target straight through to
   // LO (Bif_OPER1_EACH.cc's own guards, confirmed empirically this
   // session -- see that file); so LO_¨'s selectivity IS this derived
   // function's selectivity. No other operator is known to do this
   // safely, so every other oper stays SEL_NONE (see the .hh comment).
   //
   if (oper == &Bif_OPER1_EACH::fun)
      {
        cFunction_P LO = get_LO();
        return LO ? LO->get_selectivity() : SEL_NONE;
      }

   // Bugs31 #22 (Blake McBride): a "plain function bound only to an
   // axis" (e.g. ⌽[1], no LO/RO at all -- see this class's own doc
   // comment) stores the function itself in `oper` (the constructor's
   // generic F_or_M_or_D slot), not a real operator -- its OWN
   // selectivity (e.g. Bif_F12_ROTATE.hh's SEL_MON_X/SEL_DYA_X) must
   // still be reported here, not discarded to SEL_NONE. Otherwise this
   // same DerivedFunction, when itself used as the LO of Each just
   // above (⌽[1]¨), always falls through to SEL_NONE via that path,
   // rejecting a legal selective-specification target like
   // (⌽[1]¨V)←B even though both the non-axis Each (⌽¨V)←B and the
   // axis form without Each (⌽[1]V)←B already work.
   //
   if (!get_LO() && !get_RO())   return oper->get_selectivity();

   return SEL_NONE;
}
//────────────────────────────────────────────────────────────────────────────
bool
DerivedFunction::has_monadic_form() const
{
   // A∘.g B and A f.g B are dyadic only (Bugs41 #46)
   //
   if (oper == &Bif_OPER2_OUTER::fun || oper == &Bif_OPER2_INNER::fun)
      return false;

cFunction_P LO = get_LO();
   if (!LO)   return true;

   // f¨, f⍣N, f⍣g, and f⍤y B call f monadically; f⍨ B, f/ B etc.
   // dyadically (Bugs40 #56, f⍣g: Bugs41 #46)
   //
   // the condition g of f⍣g is always called dyadically (Z g B), so f⍣g has
   // no form at all if g has no dyadic form (Bugs42 #24)
   //
   if (oper == &Bif_OPER2_POWER::fun)
      {
        // (not get_RO(), which assumes a function, e.g. not the 2 of -⍣2)
        cFunction_P RO = right_arg.is_function() ? right_arg.get_function()
                                                 : 0;
        if (RO && !RO->has_dyadic_form())   return false;
      }

   if (oper == &Bif_OPER1_EACH::fun  ||
       oper == &Bif_OPER2_RANK::fun  ||
       oper == &Bif_OPER2_POWER::fun)
      return LO->has_monadic_form();

   if (is_dyadic_LO_oper())   return LO->has_dyadic_form();
   return true;
}
//────────────────────────────────────────────────────────────────────────────
bool
DerivedFunction::has_dyadic_form() const
{
   // A∘.g B and A f.g B call g (and f) dyadically (Bugs41 #46)
   //
   if (oper == &Bif_OPER2_OUTER::fun || oper == &Bif_OPER2_INNER::fun)
      {
        cFunction_P LO = get_LO();
        cFunction_P RO = get_RO();
        return (!LO || LO->has_dyadic_form()) &&
               (!RO || RO->has_dyadic_form());
      }

cFunction_P LO = get_LO();
   if (!LO)   return true;

   // see has_monadic_form() (Bugs42 #24)
   //
   if (oper == &Bif_OPER2_POWER::fun)
      {
        // (not get_RO(), which assumes a function, e.g. not the 2 of -⍣2)
        cFunction_P RO = right_arg.is_function() ? right_arg.get_function()
                                                 : 0;
        if (RO && !RO->has_dyadic_form())   return false;
      }

   if (oper == &Bif_OPER1_EACH::fun  ||
       oper == &Bif_OPER2_RANK::fun  ||
       oper == &Bif_OPER2_POWER::fun ||   // also f⍣g (Bugs41 #46)
       is_dyadic_LO_oper())
      return LO->has_dyadic_form();

   return true;
}
//────────────────────────────────────────────────────────────────────────────
bool
DerivedFunction::is_dyadic_LO_oper() const
{
   // f⍨ and the reductions and scans call f dyadically in both forms
   //
   return oper == &Bif_OPER1_COMMUTE::fun ||
          oper == &Bif_OPER1_REDUCE::fun  || oper == &Bif_OPER1_REDUCE1::fun ||
          oper == &Bif_OPER1_SCAN::fun    || oper == &Bif_OPER1_SCAN1::fun;
}
//════════════════════════════════════════════════════════════════════════════
UCS_string
DerivedFunction::get_name() const
{
UCS_string name;
   name << "(";

   if (left_arg.is_function())   name << left_arg.get_function()->get_name();
   else                          name << "VAL";
   name << " ";

   name << oper->get_name();
   if (axis)   name << "[]";

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator
      {
        name << " ";
        if (right_arg.is_function())
           name << right_arg.get_function()->get_name();
        else
           name << "VAL";
      }

   name << ")";
   return name;
}
//────────────────────────────────────────────────────────────────────────────
bool
DerivedFunction::has_result() const
{
   if (!oper->has_result())   return false;   // unlikely
   if (left_arg.is_function())   return left_arg.get_function()->has_result();
   return true;   // operator bound to left value
}
//────────────────────────────────────────────────────────────────────────────
int
DerivedFunction::get_fun_valence() const
{
   // every derived function is a TOK_FUN2, but e.g. the function derived
   // from a monadic-only defined operator, or f¨ for a monadic-only f is
   // monadic (Bugs38 #105)
   //
   if (oper->get_func_ufun())   return oper->get_fun_valence();
   if (oper == &Bif_OPER1_EACH::fun && left_arg.is_function())
      return left_arg.get_function()->get_fun_valence();

   // f⍨, f⍤y, and f⍣n call f dyadically when called dyadically (f⍨ even
   // when called monadically), and f.g calls g dyadically: a monadic-only
   // f (resp. g) makes them monadic (Bugs39 #97). Likewise f/ f⌿ f\ f⍀
   // and ∘.g, which call f (resp. g) dyadically in every form (Bugs40 #90)
   //
   switch(oper->get_Id())
      {
        case ID_OPER1_COMMUTE:
        case ID_OPER2_RANK:
        case ID_OPER2_POWER:
        case ID_OPER1_REDUCE:
        case ID_OPER1_REDUCE1:
        case ID_OPER1_SCAN:
        case ID_OPER1_SCAN1:
             if (left_arg.is_function())
                return min(2, left_arg.get_function()->get_fun_valence());
             break;

        case ID_OPER2_OUTER:
             if (right_arg.is_function())
                return min(2, right_arg.get_function()->get_fun_valence());
             break;

        case ID_OPER2_INNER:
             {
               int valence = 2;
               if (left_arg.is_function())
                  valence = min(valence,
                                left_arg.get_function()->get_fun_valence());
               if (right_arg.is_function())
                  valence = min(valence,
                                right_arg.get_function()->get_fun_valence());
               return valence;
             }

        default: break;
      }
   return 2;   // ambivalent or dyadic
}
//────────────────────────────────────────────────────────────────────────────
void
DerivedFunction::unmark_all_values() const
{
   if (axis)   axis->unmark();
   if (left_arg.is_apl_val())    left_arg.get_apl_val()->unmark();

   // right_arg, not just left_arg and axis (Bugs30 #26): for a dyadic
   // operator with a value right operand (e.g. f⍤y, f⍣N), that value is
   // held here, exactly like axis/left_arg -- and destroy_derived()
   // just below already clears all three symmetrically. Omitting it
   // left a value genuinely still owned by this suspended frame's
   // derived-function cache permanently marked, so Value::print_stale()
   // reported it as a false-positive stale value until the next )SIC.
   //
   if (right_arg.is_apl_val())   right_arg.get_apl_val()->unmark();
}
//────────────────────────────────────────────────────────────────────────────
void
DerivedFunction::destroy_derived(const char * loc)
{
   Log(LOG_FunOperX)
      {
        CERR << "DerivedFunction::destroy_derived("
             << get_name() << ")" << endl;
      }

   left_arg.clear(loc);
   right_arg.clear(loc);
   axis.clear(loc);
}
//────────────────────────────────────────────────────────────────────────────
DerivedFunction::DerivedFunction(const Token * LO, cFunction_P F_or_M_or_D,
                                 const Token * RO, Value_P X, const char * loc)
   : Function(ID_USER_SYMBOL, TOK_FUN2),
     left_arg(LO ? *LO : Token()),
     oper(F_or_M_or_D),
     right_arg(RO ? *RO : Token() ),
     axis(X)
{
   Assert1(oper);

const char * sepa = "";
   Log(LOG_FunOperX)
      {
        CERR << "DerivedFunction(";
        if (left_arg.get_tag() != TOK_VOID)
           {
             CERR << "LO";
             sepa = ", ";
           }
        CERR << "F";
        sepa = ", ";
        if (right_arg.get_tag() != TOK_VOID)
           {
             CERR << sepa << "RO";
             sepa = ", ";
           }
        if (X)
           {
             CERR << sepa << "X";
             sepa = ", ";
           }
        CERR << ") at " << loc << endl;
     }
}
//────────────────────────────────────────────────────────────────────────────
DerivedFunction::~DerivedFunction()
{
   Log(LOG_FunOperX)
      {
        CERR << "~DerivedFunction()" << endl;
      }
}
//────────────────────────────────────────────────────────────────────────────
void
DerivedFunction::entering(const char * fun_name) const
{
   CERR << "entering DerivedFunction";
   print(CERR);
   CERR << "::" << fun_name << "() , this = " << voidP(this) << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
DerivedFunction::print_properties(ostream & out, int indent) const
{
UCS_string ind(indent, UNI_SPACE);
   out << ind << "Function derived from operator" << endl
       << ind << "Left Function: ";
   if (left_arg.is_function())   left_arg.get_function()->print(out);
   else                          out << "VAL";
   out << endl << ind << "Operator:  ";
   oper->print(out);
   if (axis)   out << "Axis: " << *axis << endl;

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator
      {
         out << ind << "Right Function:  ";
        if (right_arg.is_function())   right_arg.get_function()->print(out);
        else                           out << "VAL";
      }

   out << endl;
}
//════════════════════════════════════════════════════════════════════════════
// The 4 eval_XXX() below unify what used to be 5 separate subclasses (see
// the class comment in DerivedFunction.hh). Each dispatches purely on
// which of left_arg/right_arg/axis are populated -- exactly reproducing
// each of the 5 old shapes' behavior:
//
//   left_arg   right_arg   axis(member)   old class
//   --------   ---------   ------------   -----------------
//   unset      unset       set            Derived_F_X
//   set        unset       unset          Derived_LO_M
//   set        unset       set            Derived_LO_M_X
//   set        set         unset          Derived_LO_D_RO
//   set        set         set            Derived_LO_D_X_RO
//
// eval_XB()/eval_AXB() (the call-time-axis entry points) fall to
// Function::eval_XB()/eval_AXB()'s phrase_error() default whenever
// no_call_time_axis() is true, i.e. for Derived_F_X (no left operand at
// all) and Derived_LO_D_X_RO (already has LO+RO+a member axis) -- neither
// of those two shapes ever supported a further call-time axis; that
// non-support is preserved exactly, not "completed".
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_AB(cValue_R A, cValue_R B) const
{
   Log(LOG_FunOperX)   entering("eval_AB");

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator (LO D RO)
      {
        Token & left  = const_cast<Token &>(left_arg);
        Token & right = const_cast<Token &>(right_arg);
        if (!axis)   return oper->eval_ALRB(A, left, right, B);
        else         return oper->eval_ALRXB(A, left, right, *axis, B);
      }

   if (left_arg.get_tag() != TOK_VOID)   // monadic operator (LO M)
      {
        // eval_ALB()/eval_ALXB() already push LO as a function OR a
        // value correctly (UserFunction::eval_ALB()). Bugs27 #50.
        Token & left = const_cast<Token &>(left_arg);
        if (!axis)   return oper->eval_ALB(A, left, B);
        else         return oper->eval_ALXB(A, left, *axis, B);
      }

   // plain function bound to an axis, no operator (F X)
   return oper->eval_AXB(A, *axis, B);
}
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_B(cValue_R B) const
{
   Log(LOG_FunOperX)   entering("eval_B");

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator (LO D RO)
      {
        Token & left  = const_cast<Token &>(left_arg);
        Token & right = const_cast<Token &>(right_arg);
        if (!axis)   return oper->eval_LRB(left, right, B);
        else         return oper->eval_LRXB(left, right, *axis, B);
      }

   if (left_arg.get_tag() != TOK_VOID)   // monadic operator (LO M)
      {
        // eval_LB()/eval_LXB() already push LO as a function OR a
        // value correctly (UserFunction::eval_LB()). Bugs27 #50.
        Token & left = const_cast<Token &>(left_arg);
        if (!axis)   return oper->eval_LB(left, B);
        else         return oper->eval_LXB(left, *axis, B);
      }

   // plain function bound to an axis, no operator (F X)
   return oper->eval_XB(*axis, B);
}
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_AXB(cValue_R A, cValue_R X, cValue_R B) const
{
   Log(LOG_FunOperX)   entering("eval_AXB");

   if (no_call_time_axis())   return Function::eval_AXB(A, X, B);

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator (LO D RO)
      {
        Token & left  = const_cast<Token &>(left_arg);
        Token & right = const_cast<Token &>(right_arg);
        return oper->eval_ALRXB(A, left, right, X, B);
      }

   // monadic operator (LO M or LO M X); call-time X overrides any
   // member axis
   Token & left = const_cast<Token &>(left_arg);
   return oper->eval_ALXB(A, left, X, B);
}
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_XB(cValue_R X, cValue_R B) const
{
   Log(LOG_FunOperX)   entering("eval_XB");

   if (no_call_time_axis())   return Function::eval_XB(X, B);

   if (right_arg.get_tag() != TOK_VOID)   // dyadic operator (LO D RO)
      {
        Token & left  = const_cast<Token &>(left_arg);
        Token & right = const_cast<Token &>(right_arg);
        return oper->eval_LRXB(left, right, X, B);
      }

   // monadic operator (LO M or LO M X). Use the call-time axis X, not
   // a (possibly unset, or already-baked-in) member axis -- this was
   // the actual bug behind (+/)[1]M silently ignoring [1]. Bugs27 #50.
   //
   // Bugs28 #91: that fix was right when the member axis is UNSET
   // (0, e.g. (+/)[1]M -- no_call_time_axis() above already handles
   // the "left_arg is TOK_VOID" no-LO shape, but not this one), but it
   // silently overrode one that was already baked in at parse time
   // (e.g. "+/[1]" via reduce_F_M_C_) instead of rejecting a second,
   // redundant axis -- so +/[1][2]M silently discarded the [1] and
   // used [2], instead of SYNTAX ERROR the way every OTHER two-axis
   // form on a derived function already is.
   //
   if (axis)   SYNTAX_ERROR;

   Token & left = const_cast<Token &>(left_arg);
   return oper->eval_LXB(left, X, B);
}
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_fill_AB(cValue_R A, cValue_R B) const
{
   // Function's own default (a hard DOMAIN_ERROR) is too conservative
   // for a simple case like +/, +\, or ⌽¨ used as the LO of an empty-
   // frame LO⍤y (Bif_OPER2_RANK.cc's do_ALyXB()/do_LyXB()) or similarly
   // as the RO of an empty A∘.RO B (Bif_OPER2_OUTER.cc) -- those
   // callers only need the SHAPE of one chunk's result (they reshape
   // or take a single prototype cell from it afterward, discarding the
   // actual values), so simply evaluating normally on the placeholder
   // argument(s) they pass in is safe and correct, mirroring
   // PrimitiveFunction::eval_fill_AB()'s identical "just evaluate"
   // approach.
   //
   // But it is NOT safe unconditionally: a derived function whose
   // chain may_push_SI() (e.g. {⍵+1}⍣2 -- LO is a lambda) can, when
   // actually evaluated here, end up invoking a macro-implemented
   // operator (Z__LO_POWER_N_B etc.) from deep inside this same call
   // (do_LyXB() -> eval_fill_B() -> eval_B() -> the macro), a context
   // the macro's own error-reporting does not expect -- confirmed live
   // to hit an internal Assert (Executable.cc:443,
   // body_from_to.low != -1) rather than a clean DOMAIN_ERROR, for
   // ({⍵+1}⍣2⍤1)0 3⍴0. Falling back to the same hard DOMAIN_ERROR as
   // before for that shape is not worse than the pre-fix behavior (a
   // DOMAIN_ERROR either way) -- fixing that macro/nested-SI
   // interaction for real is a separate, deeper piece of work. See
   // Bugs27 #28.
   //
   // a chain that contains a system function is not executed, e.g. for
   // ⎕ES⍨¨'' (see QuadFunction::eval_fill_AB(), Bugs39 #90)
   //
   if (contains_system_function())   return Token(TOK_APL_VALUE1,
                                                  CLONE(&B, LOC));

   // a defined operator or operand: the identity (LRM Figure 20), like
   // UserFunction::eval_fill_AB()
   //
   if (contains_defined())   return Token(TOK_APL_VALUE1, CLONE(&B, LOC));

   // A f¨ B and A∘.g B: the fill of f resp. g for every (pair of) items
   // (LRM p. 110, Bugs41 #47)
   //
   if (oper == &Bif_OPER1_EACH::fun && left_arg.is_function())
      return Token(TOK_APL_VALUE1,
                   each_outer_fill(left_arg.get_function(), false, &A, B));
   if (oper == &Bif_OPER2_OUTER::fun && right_arg.is_function())
      return Token(TOK_APL_VALUE1,
                   each_outer_fill(right_arg.get_function(), true, &A, B));

   // only primitive operators and functions, but implemented by a macro
   // (e.g. ×⍤0): like f¨ and ∘.f (LRM p. 110), the fill function of the
   // operand, so that the macro remains invisible (Bugs40 #55)
   //
   if (may_push_SI())
      {
        // ⍤ applies its operand to the cells (Bugs41 #41)
        //
        if (oper == &Bif_OPER2_RANK::fun && left_arg.is_function() &&
            right_arg.is_apl_val())
           return Bif_OPER2_RANK::fill_ALyB(left_arg.get_function(),
                                            *right_arg.get_apl_val(), &A, B,
                                            axis.get());   // Bugs42 #23

        // a reduction folds g along an axis (Bugs42 #29)
        //
        if (Value_P Z = reduce_fill(&A, B))   return Token(TOK_APL_VALUE1, Z);

        if (const Function * fun = fill_operand())
           return (oper == &Bif_OPER1_COMMUTE::fun) ? fun->eval_fill_AB(B, A)
                                                     : fun->eval_fill_AB(A, B);
        return Function::eval_fill_AB(A, B);
      }
   return eval_AB(A, B);
}
//────────────────────────────────────────────────────────────────────────────
bool
DerivedFunction::contains_system_function() const
{
   if (dynamic_cast<const QuadFunction *>(oper))   return true;

const Token * operands[] = { &left_arg, &right_arg };
   loop(o, 2)
      {
        const Token & tok = *operands[o];
        if (!tok.is_function())   continue;
        const Function * fun = tok.get_function();
        if (dynamic_cast<const QuadFunction *>(fun))   return true;
        if (const DerivedFunction * dfun =
                  dynamic_cast<const DerivedFunction *>(fun))
           {
             if (dfun->contains_system_function())   return true;
           }
      }
   return false;
}
//────────────────────────────────────────────────────────────────────────────
Token
DerivedFunction::eval_fill_B(cValue_R B) const
{
   // see eval_fill_AB() above for the may_push_SI() guard's rationale.
   //
   if (contains_system_function())   return Token(TOK_APL_VALUE1,
                                                  CLONE(&B, LOC));
   if (contains_defined())   return Token(TOK_APL_VALUE1, CLONE(&B, LOC));

   // f¨ B: the fill of f for every item (LRM p. 110, Bugs41 #47)
   //
   if (oper == &Bif_OPER1_EACH::fun && left_arg.is_function())
      return Token(TOK_APL_VALUE1,
                   each_outer_fill(left_arg.get_function(), false, 0, B));

   if (may_push_SI())
      {
        // ⍤ applies its operand to the cells (Bugs41 #41)
        //
        if (oper == &Bif_OPER2_RANK::fun && left_arg.is_function() &&
            right_arg.is_apl_val())
           return Bif_OPER2_RANK::fill_ALyB(left_arg.get_function(),
                                            *right_arg.get_apl_val(), 0, B,
                                            axis.get());   // Bugs42 #23

        // a reduction folds g along an axis (Bugs42 #29)
        //
        if (Value_P Z = reduce_fill(0, B))   return Token(TOK_APL_VALUE1, Z);

        if (const Function * fun = fill_operand())
           return (oper == &Bif_OPER1_COMMUTE::fun) ? fun->eval_fill_AB(B, B)
                                                     : fun->eval_fill_B(B);
        return Function::eval_fill_B(B);
      }
   return eval_B(B);
}
//────────────────────────────────────────────────────────────────────────────
Value_P
DerivedFunction::reduce_fill(const cValue * A, const cValue & B) const
{
const bool scan = oper == &Bif_OPER1_SCAN::fun ||
                  oper == &Bif_OPER1_SCAN1::fun;   // Bugs43 #32
   if (!scan && oper != &Bif_OPER1_REDUCE::fun &&
                oper != &Bif_OPER1_REDUCE1::fun)   return Value_P();
   if (scan && A)   return Value_P();
   if (!left_arg.is_function())   return Value_P();
const Function * g = left_arg.get_function();

   // the reduced axis: the last (/ \) or the first (⌿ ⍀), or [X]
   //
   if (B.get_rank() == 0)   return Value_P();
const bool last_axis = oper == &Bif_OPER1_REDUCE::fun ||
                       oper == &Bif_OPER1_SCAN::fun;
sRank ax = last_axis ? B.get_rank() - 1 : 0;
   if (!!axis)
      {
        Cell cache;
        if (!axis->is_scalar_or_len1_vector() ||
            !axis->get_cfirst(cache).is_near_int())   return Value_P();
        ax = axis->get_cfirst(cache).get_near_int() - Workspace::get_IO();
        if (ax < 0 || ax >= sRank(B.get_rank()))   return Value_P();
      }
const ShapeItem len = B.get_shape_item(ax);

   // the number of items that are folded: all (g/B and the last item of
   // g\B) or the window of A g/B. The window len+1 is valid, its result
   // is empty along the axis (Bugs43 #32).
   //
ShapeItem n = len;
Shape shape_Z = scan ? B.get_shape() : B.get_shape().without_axis(ax);
   if (A)
      {
        Cell cache;
        if (!A->is_scalar_or_len1_vector() ||
            !A->get_cfirst(cache).is_near_int())   return Value_P();
        n = A->get_cfirst(cache).get_near_int();
        if (n < 0)   n = -n;
        if (n == 0 || n > len + 1)   return Value_P();
        shape_Z = B.get_shape();
        shape_Z.set_shape_item(ax, len - n + 1);
      }
   if (n == 0)   return Value_P();   // identity

   // a1 g a2 g ... an for the (fill) items a of B. All items are the same,
   // so the fold of k+1 items is item g (the fold of k items), and once a
   // fold no longer changes (e.g. +⍤0), all further folds are the same.
   // A fold that keeps changing (e.g. ,⍤0) costs time and space that grow
   // with n, therefore it is bounded (Bugs43 #32).
   //
Value_P item;
   {
     Cell cache;
     const Cell & cell = B.get_cfirst(cache);
     if (cell.is_pointer_cell())   item = cell.get_pointer_value();
     else   { item = Value_P(LOC);   item->next_ravel_Cell(cell);
              item->check_value(LOC); }
   }

   // folds[k] is the fold of k+1 items (only the distinct ones for a scan)
   //
std::vector<Value_P> folds;
   folds.push_back(item);
Value_P acc = item;
bool fixpoint = false;
   for (ShapeItem i = 1; i < n && !fixpoint; ++i)
       {
         if (i >= 10000)   return Value_P();   // too long
         const Token tok = g->eval_fill_AB(*item, *acc);
         if (!tok.is_apl_val())   return Value_P();
         const Value_P next = tok.get_apl_val();
         fixpoint = Bif_F12_EQUIV::do_eval_AB(*next, *acc);
         acc = next;
         if (scan && !fixpoint)   folds.push_back(acc);
       }

Value_P Z(shape_Z, LOC);
   if (scan)   // item k along the axis is the fold of k+1 items
      {
        ShapeItem h = 1;   // the items above ax
        loop(r, ax)   h *= B.get_shape_item(r);
        ShapeItem l = 1;   // the items below ax
        for (sRank r = ax + 1; r < sRank(B.get_rank()); ++r)
            l *= B.get_shape_item(r);
        loop(hh, h)
        loop(k, len)
        {
          const ShapeItem f = k < ShapeItem(folds.size()) ? k
                                                         : folds.size() - 1;
          loop(ll, l)   Z->next_ravel_Value(folds[f].get());
        }
        if (Z->element_count() == 0)   // prototype: the fold of one item
           Z->set_ravel_Value(0, item.get());
      }
   else
      {
        loop(z, Z->nz_element_count())   Z->set_ravel_Value(z, acc.get());
      }
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
/// item i of V as a value
static Value_P
fill_item(const cValue & V, ShapeItem i)
{
Cell cache;
const Cell & cell = V.get_cravel(i, cache);
   if (cell.is_pointer_cell())   return cell.get_pointer_value();
Value_P Z(LOC);
   Z->next_ravel_Cell(cell);
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
Value_P
DerivedFunction::each_outer_fill(const Function * fun, bool outer,
                                 const cValue * A, const cValue & B)
{
   // the shape of the result: that of B (or of the non-scalar A) for f¨,
   // and (⍴A),⍴B for ∘.g
   //
   // A f¨ B: a single item of A or B is extended (like f¨ does). If A and B
   // do not conform (the non-empty case would fail), then the fill is that
   // of the item of the empty argument with itself (Bugs41 #64, Bugs42 #1)
   //
const bool ext_A = A && !outer && A->element_count() == 1
                                && B.element_count() != 1;
const bool ext_B = A && !outer && !ext_A && B.element_count() == 1;
   if (A && !outer && !ext_A && !ext_B && A->get_shape() != B.get_shape())
      {
        const cValue & item = fill_prefer_A ? *A : B;
        return each_outer_fill(fun, false, &item, item);
      }

Shape shape_Z = B.get_shape();
   if (outer)       shape_Z = A->get_shape() + B.get_shape();
   else if (ext_B)  shape_Z = A->get_shape();

   // two single items: the shape of the one with the higher rank, like
   // the non-empty f¨ (Bugs43 #22)
   //
   if (ext_B && A->element_count() == 1 && B.get_rank() > A->get_rank())
      shape_Z = B.get_shape();

const ShapeItem len_B = B.element_count();
const ShapeItem count = shape_Z.get_volume();
Value_P Z(shape_Z, LOC);
   loop(z, count ? count : 1)   // at least the prototype
      {
        ShapeItem a = 0, b = 0;
        if (outer)   { a = z / (len_B ? len_B : 1);
                       b = z % (len_B ? len_B : 1); }
        else         { a = ext_A ? 0 : z;   b = ext_B ? 0 : z; }
        if (count == 0)   a = b = 0;   // the prototypes

        Value_P B1 = fill_item(B, b);
        const Token tok = A ? fun->eval_fill_AB(*fill_item(*A, a), *B1)
                            : fun->eval_fill_B(*B1);
        if (!tok.is_apl_val())   DOMAIN_ERROR;
        Z->set_ravel_Value(z, tok.get_apl_val().get());
      }
   Z->check_value(LOC);
   return Z;
}
//────────────────────────────────────────────────────────────────────────────
const Function *
DerivedFunction::fill_operand() const
{
   // the function operand whose fill function is the fill function of this
   // (primitive) derived function: LO, or else RO.
   //
   if (left_arg .is_function())   return left_arg .get_function();
   if (right_arg.is_function())   return right_arg.get_function();
   return 0;
}
//════════════════════════════════════════════════════════════════════════════
// DerivedFunctionCache's constructor, destructor, get(), reserve_slot(),
// construct_at(), and reset() are all trivial enough to live inline in
// DerivedFunction.hh; nothing further to define here.
//════════════════════════════════════════════════════════════════════════════
