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

#include <errno.h>
#include <string.h>
#include <sys/stat.h>

#include <fstream>
#include <map>

using namespace std;

#include "Archive.hh"
#include "Bif_F1_EXECUTE.hh"
#include "CRC32.hh"
#include "Command.hh"
#include "InputFile.hh"
#include "IO_Files.hh"
#include "LibPaths.hh"
#include "Output.hh"
#include "Quad_CC.hh"
#include "Quad_FFT.hh"
#include "Quad_FX.hh"
#include "Quad_GTK.hh"
#include "Quad_JSON.hh"
#include "Quad_MAP.hh"
#include "Quad_PLOT.hh"
#include "Quad_PNG.hh"
#include "Quad_RVAL.hh"
#include "Quad_SQL.hh"
#include "Quad_TF.hh"
#include "Quad_XML.hh"
#include "StateIndicator.hh"
#include "SystemVariable.hh"
#include "UserFunction.hh"
#include "UserPreferences.hh"
#include "Quad_CR.hh"
#include "Workspace.hh"

// first of all: inline functions...
//════════════════════════════════════════════════════════════════════════════
Error *
Workspace::get_error()
{
   return &StateIndicator::get_error(SI_top());
}
//────────────────────────────────────────────────────────────────────────────
int
Workspace::SI_entry_count()
{
   return SI_top() ? (SI_top()->get_level() + 1) : 0;
}
//────────────────────────────────────────────────────────────────────────────
Workspace::Workspace()
// : prompt(U"-----> "),
#if 0 && MINGW_SRC
   // U+2207 (∇) must be in the same render pass as APL Functional Symbols
   // (U+2360–U+237F, e.g. ⍴=U+2374) for them to display.  For WriteConsoleW
   // (CIN echo) the render pass covers one screen row; for cout/cerr it covers
   // one flush batch.  std::endl (flush+newline) starts a new render pass and
   // resets the effect.  The prompt places ∇ on the same row as user input so
   // every keystroke's render pass includes ∇, making ⍴ and friends visible.
   : prompt(U"  ∇   "),
#else
   : prompt(U"      "),
#endif
     top_SI(0),
     WS_id(U"CLEAR WS", true)
{
/// Read-Only System Variable
#define ro_sv_def(x, str, _txt)                         \
   if (*str) { UCS_string q(UNI_Quad_Quad);   q << str; \
   distinguished_names.add_variable(q, ID_ ## x, &v_ ## x); }

/// Read/Write System Variable
#define rw_sv_def(x, str, _txt)                         \
   if (*str) { UCS_string q(UNI_Quad_Quad);   q << str; \
   distinguished_names.add_variable(q, ID_ ## x, &v_ ## x); }

/// System Function
#define sf_def(x, str, _txt)                            \
   if (*str) { UCS_string q(UNI_Quad_Quad);   q << str; \
   distinguished_names.add_function(q, ID_ ## x, &x::fun); }

#include "SystemVariable.def"

   // (re-) instantiate ⎕CR, ⎕EC, and ⎕ES needed by macros...
   // This is (in theory) not needed, but may be for some compilers
   //
   new (&Quad_CR::fun)   Quad_CR;
   new (&Quad_EC::fun)   Quad_EC;
   new (&Quad_ES::fun)   Quad_ES;
}
//────────────────────────────────────────────────────────────────────────────
bool
Workspace::is_CLEAR_WS()
{
   return get_WSID().get_name()
                    .compare(UCS_ASCII_string("CLEAR WS")) == COMP_EQ;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::push_SI(const Executable * fun, const char * loc)
{
   Assert1(fun);

   // restore the SI depth limit that was automatically cleared when it
   // was reached (below), once the SI was unwound, e.g. by )SIC (Bugs39 #17)
   //
   if (Quad_SYL::si_depth_limit_cleared && Quad_SYL::si_depth_limit == 0 &&
       (SI_top() == 0 ||
        SI_top()->get_level() < Quad_SYL::si_depth_limit_cleared / 2))
      {
        Quad_SYL::si_depth_limit = Quad_SYL::si_depth_limit_cleared;
        Quad_SYL::si_depth_limit_cleared = 0;
        Quad_SYL::si_depth_backstop = 0;
      }

   // while the limit is cleared, a resumed (→⍬) runaway recursion is
   // stopped again after as many further levels as the limit had, rather
   // than running until the interpreter dies with std::bad_alloc (Bugs40 #6)
   //
const bool backstop = Quad_SYL::si_depth_limit == 0 && SI_top() &&
                      Quad_SYL::si_depth_backstop &&
                      Quad_SYL::si_depth_backstop <= SI_top()->get_level();

   if (backstop || (Quad_SYL::si_depth_limit && SI_top() &&
                    Quad_SYL::si_depth_limit <= SI_top()->get_level()))
      {
        MORE_ERROR() <<
"the system limit on SI depth (as set in ⎕SYL["
<< (Quad_SYL::SYL_SI_DEPTH_LIMIT + Workspace::get_IO())
<< ";2]) was reached\n"
"(and to avoid lock-up, this system limit in ⎕SYL was automatically cleared).";

        // the limit is restored (see below) once the SI was unwound.
        // Otherwise the next runaway recursion of the session ended the
        // interpreter with std::bad_alloc (Bugs39 #17).
        //
        if (!backstop)
           {
             Quad_SYL::si_depth_limit_cleared = Quad_SYL::si_depth_limit;
             Quad_SYL::si_depth_limit = 0;
           }
        Quad_SYL::si_depth_backstop = SI_top()->get_level() +
                                      Quad_SYL::si_depth_limit_cleared;

        // Setting these flags alone (the old behaviour) is not enough: a
        // single statement recursing from inside itself (the common
        // case, e.g. ∇Z←F N ⋄ Z←F N+1 ⋄ ∇) never reaches the end-of-line
        // check (Prefix::check_interrupt_or_attention()) that would have
        // consulted them -- push_SI() runs on every call, deep inside
        // that same still-unfinished statement, so throwing HERE, at the
        // exact push that would exceed the limit, is what actually stops
        // the recursion instead of only setting flags nothing reads
        // until a line boundary that is never reached. See Bugs27 #17.
        //
        // Only throw: the flags that were also set here were never
        // consumed if the push failed before a new SI entry existed (e.g.
        // for an immediate-execution statement), so the next statement got
        // a spurious INTERRUPT (Bugs38 #79).
        //
        // An immediate-execution statement that cannot be pushed is the
        // failed statement: report it (as for a parse error) instead of
        // the line of (and in the ⎕EM/⎕ET of) the suspended function on
        // top of the SI (Bugs39 #61).
        //
        if (fun->get_parse_mode() == PM_STATEMENT_LIST)
           {
             Error error(E_SYS_LIMIT_SIDEPTH, LOC);
             UCS_string line_2(Workspace::get_prompt());
             const int margin = line_2.size();
             line_2 << fun->get_text(0);
             error.set_error_line_2(line_2, margin, margin);
             throw error;
           }
        LIMIT_ERROR_SIDEPTH;
      }

   if (Value::check_WS_FULL(__FUNCTION__, 1000, LOC))
      {
        if (SI_top() && SI_top()->get_executable() &&
             the_workspace.SI_entry_count() > 100)
            MORE_ERROR() <<
          "Value::check_WS_FULL() complained when calling a defined function.\n"
          "This was most likely caused by some infinite recursion involving "
             << SI_top()->get_executable()->get_name();
        else
           MORE_ERROR() <<
           "Value::check_WS_FULL() complained when calling a defined function";
        WS_FULL;
      }

   try
      {
         StateIndicator * old_top = SI_top();
         the_workspace.top_SI = new StateIndicator(fun, old_top);
         if (the_workspace.top_SI == 0)
            {
              MORE_ERROR() <<
              "malloc() → 0 when calling a defined function";
              the_workspace.top_SI = old_top;
              WS_FULL;
            }
      }
   catch (const std::bad_alloc & e)
      {
         if (SI_top() && SI_top()->get_executable() &&
             the_workspace.SI_entry_count() > 100)
            MORE_ERROR() <<
            "std::bad_alloc exception when calling a defined function\n"
            "This was most likely caused by some infinite recursion involving "
            << SI_top()->get_executable()->get_name();
         else
            MORE_ERROR() <<
            "std::bad_alloc exception when calling a defined function";
         WS_FULL;
      }

   Log(LOG_StateIndicator__push_pop)
      {
        CERR << "Push  SI[" <<  SI_top()->get_level() << "] "
             << "pmode=" << fun->get_parse_mode()
             << " exec=" << fun << " "
             << fun->get_name();

        CERR << " new SI is " << voidP(SI_top())
             << " at " << loc << endl;
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::pop_SI(const char * loc)
{
   Assert(SI_top());
const Executable * exec = SI_top()->get_executable();
   Assert1(exec);

   Log(LOG_StateIndicator__push_pop)
      {
        CERR << "Pop  SI[" <<  SI_top()->get_level() << "] "
             << "pmode=" << exec->get_parse_mode()
             << " exec=" << exec << " ";

        if (exec->get_exec_ufun())   CERR << exec->get_exec_ufun()->get_name();
        else                    CERR << SI_top()->get_parse_mode_name();
        CERR << " " << voidP(SI_top())
             << " at " << loc << endl;
      }

   // remove the top SI
   //
StateIndicator * del = SI_top();
   the_workspace.top_SI = del->get_parent();
   delete del;
}
//────────────────────────────────────────────────────────────────────────────
uint64_t
Workspace::get_RL(uint64_t mod)
{
   // we discard random numbers >= max_rand in order to avoid a bias
   // towards small numbers
   //
const uint64_t max_rand = 0xFFFFFFFFFFFFFFFFULL - (0xFFFFFFFFFFFFFFFFULL % mod);
uint64_t rand = the_workspace.v_Quad_RL.get_random();

   do { rand ^= rand >> 11;
        rand ^= rand << 29;
        rand ^= rand >> 14;
      } while (rand >= max_rand);

   return rand % mod;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::clear_error(const char * loc)
{
   // clear errors up to (including) next user defined function (see ⎕ET)
   //
   for (StateIndicator * si = the_workspace.SI_top(); si; si = si->get_parent())
       {
         new (&StateIndicator::get_error(si)) Error(E_NO_ERROR, LOC);
         if (si->get_parse_mode() == PM_FUNCTION)   break;
       }
}
//────────────────────────────────────────────────────────────────────────────
StateIndicator *
Workspace::SI_top_fun()
{
   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       {
         if (si->get_parse_mode() != PM_FUNCTION)   continue;

         // skip an internal macro frame (Bugs30 #2): a macro's own
         // native lines (e.g. Z__A_Quad_EB_B's →(μ7=3)/0) never reach
         // this function at all -- jump_to_line() resolves those
         // directly against the macro's own get_exec_ufun(), in place,
         // without ever consulting SI_top_fun() -- so skipping macro
         // frames here only affects a →N escaping from something
         // *underneath* the macro (a nested ⍎, as ⎕EA/⎕EB's macros run
         // their A/B operands), which must resolve against the nearest
         // REAL (non-macro) enclosing function instead, exactly as if
         // the macro were not on the )SI at all -- otherwise e.g.
         // '→1' ⎕EB '2+2' resolves →1 to the macro's own line 1 (the
         // very statement that runs A), looping forever.
         //
         if (si->get_executable()->get_exec_ufun()->is_macro())   continue;

         return si;
       }

   return 0;   // no context wirh parse mode PM_FUNCTION
}
//────────────────────────────────────────────────────────────────────────────
StateIndicator *
Workspace::SI_top_error(bool quad_LRX)
{
   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       {
         if (StateIndicator::get_error(si).get_error_code() != E_NO_ERROR)
            {
              if (!quad_LRX ||   // ⎕L, ⎕R, or ⎕X not required
                  si->get_prefix().has_quad_LRX())   return si;
            }
       }

   return 0;   // no context with an error
}
//────────────────────────────────────────────────────────────────────────────
Token
Workspace::immediate_execution(bool exit_on_error)
{
   for (;;)
       {
         try
            {
              Command::process_lines();
              flush_expunged();
            }
         catch (Error & err)
            {
              if (!err.get_print_loc())
                 {
                   if (err.get_error_code() != E_DEFN_ERROR)
                      {
                        err.print_EM(UERR, LOC);
                        if (err.get_error_code() == E_SYNTAX_ERROR)   {}
                        else
                           {
                             CERR << __FUNCTION__ << "() caught APL error "
                                  << HEX(err.get_error_code()) << " ("
                                  << err.error_name(err.get_error_code()) << ")"
                                  << endl;
                           }

                        IO_Files::apl_error(LOC);
                      }
                 }
              // not for an (expected) error inside a running testcase,
              // e.g. a DEFN ERROR of the ∇-editor: --TM 4 exits after a
              // failed testcase (stop_after_failed_file(), Bugs41 #62)
              //
              if (exit_on_error && !InputFile::is_validating())
                 return Token(TOK_OFF);
            }
         catch (const std::bad_alloc & e)
            {
              CERR << "*** " << __FUNCTION__
                   << "() caught bad_alloc: " << e.what() << " ***" << endl;
              if (the_workspace.SI_entry_count() > 100)
                 CERR << ")SI depth is " << the_workspace.SI_entry_count()
                      <<  "; )SIC is strongly recommended !!!"
                      << endl;
              try { WS_FULL } catch (Error &) {}
                              catch (...) { FIXME; }
              if (exit_on_error)   return Token(TOK_OFF);
            }

         catch (...)
            { FIXME; }
      }

   return Token(TOK_ESCAPE);
}
//────────────────────────────────────────────────────────────────────────────
const NamedObject *
Workspace::lookup_existing_name(const UCS_string & name)
{
   if (name.size() == 0)   return 0;

   if (Avec::is_quad(name[0]))   // distinguished name
      {
        int len;
        Token tok = get_quad(name, len);
        if (len == 1)                          return 0;
        if (name.ssize() != len)               return 0;
        if (tok.get_Class() == TC_SYMBOL)      return tok.get_sym_ptr();
        if (tok.get_Class() == TC_FUN0)        return tok.get_function();
        if (tok.get_Class() == TC_FUN1)        return tok.get_function();
        if (tok.get_Class() == TC_FUN2)        return tok.get_function();

        Assert(0);
      }

   // user defined variable or function
   //
Symbol * sym = the_workspace.symbol_table.lookup_existing_symbol(name);
   if (sym == 0)   return 0;

   switch(sym->get_NC())
      {
        case NC_VARIABLE: return sym;

        case NC_FUNCTION:
        case NC_OPERATOR: return sym->get_function();
        default:          return 0;
      }
}
//────────────────────────────────────────────────────────────────────────────
Symbol *
Workspace::lookup_existing_symbol(const UCS_string & symbol_name)
{
   if (symbol_name.size() == 0)   return 0;

   if (Avec::is_quad(symbol_name[0]))   // distinguished name
      {
        int len;
        Token tok = get_quad(symbol_name, len);
        if (symbol_name.ssize() != len)     return 0;
        if (tok.get_Class() != TC_SYMBOL)   return 0;   // system function

        return tok.get_sym_ptr();
      }

   return the_workspace.symbol_table.lookup_existing_symbol(symbol_name);
}
//────────────────────────────────────────────────────────────────────────────
Token
Workspace::get_quad(const UCS_string & ucs, int & len)
{
   if (ucs.size() == 0 || !Avec::is_quad(ucs[0]))
     {
       len = 0;
       return Token();
     }

   // a distinguished name is ⎕ followed by ALL name characters (as ABX is
   // one name and not AB X). Only an exact match is a system name; the
   // longest known prefix was taken before, e.g. ⎕PPX←7 was ⎕PP X←7 and
   // assigned the user variable X (Bugs34 #21).
   //
UCS_string name(UNI_Quad_Quad);
   for (ShapeItem u = 1; u < ucs.ssize(); ++u)
      {
        Unicode uni = ucs[u];
        if (!Avec::is_symbol_char(uni))   break;

        if (uni >= 'a' && uni <= 'z')   uni = Unicode(uni - 0x20);
        name << uni;
      }

SystemName * dn = name.size() == 1 ? 0
                : the_workspace.distinguished_names.lookup_existing_symbol(name);
   if (dn == 0)   // ⎕ alone, or an unknown name ⎕xxx (then len < ⍴⎕xxx)
      {
        len = 1;
        return Token(TOK_Quad_Quad, &the_workspace.v_Quad_Quad);
      }

   len = name.size();
   if (dn->get_variable())   return dn->get_variable()->get_token();
   else                      return dn->get_function()->get_token();
}
//────────────────────────────────────────────────────────────────────────────
StateIndicator *
Workspace::oldest_exec(const Executable * exec)
{
StateIndicator * ret = 0;

   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       if (exec == si->get_executable())   ret = si;   // maybe not yet oldest

   return ret;
}
//────────────────────────────────────────────────────────────────────────────
bool
Workspace::is_bound_as_operand(const UserFunction * ufun)
{
   for (const StateIndicator * si = SI_top(); si; si = si->get_parent())
       {
         const Executable * exec = si->get_executable();
         if (exec == 0)                          continue;

         const UserFunction * frame_ufun = exec->get_exec_ufun();
         if (frame_ufun == 0)                    continue;   // not a ∇ call
         if (frame_ufun == ufun)                 continue;   // covered by
                                                          // oldest_exec()

         const UserFunction_header & header = frame_ufun->get_header();
         const Symbol * cands[] = { header.LO(), header.RO(), header.FUN() };
         loop(c, sizeof(cands)/sizeof(*cands))
             {
               const Symbol * sym = cands[c];
               if (sym == 0)                             continue;
               if (!(sym->get_NC() & NC_FUN_OPER))        continue;
               if (sym->get_function()->get_func_ufun() == ufun)   return true;
             }
       }

   return false;
}
//────────────────────────────────────────────────────────────────────────────
bool
Workspace::is_called(const UCS_string & funname)
{
   // return true if the current-referent of funname is pendant
   //
Symbol * current_referent = lookup_existing_symbol(funname);
   if (current_referent == 0)   return false;   // no such symbol

   Assert(current_referent->get_Id() == ID_USER_SYMBOL);

const NameClass nc = current_referent->get_NC();
   if (nc != NC_FUNCTION && nc != NC_OPERATOR)   return false;

const Function * fun = current_referent->get_function();
   Assert(fun);

const UserFunction * ufun = fun->get_func_ufun();
   if (!ufun)   return false;         // not a defined function

   for (const StateIndicator * si = SI_top(); si; si = si->get_parent())
      {
        if (si->uses_function(ufun))   return true;
      }

   return false;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::write_OUT(FILE * out, const UCS_string_vector & objects)
{
uint64_t seq = 1;   // sequence number for records written

   // if objects is empty then write all user defined objects and some system
   // variables
   //
   if (objects.size() == 0)   // all objects plus some system variables
      {
        get_v_Quad_CT().write_OUT(out, seq);
        get_v_Quad_FC().write_OUT(out, seq);
        get_v_Quad_IO().write_OUT(out, seq);
        get_v_Quad_LX().write_OUT(out, seq);
        get_v_Quad_PP().write_OUT(out, seq);
        get_v_Quad_PR().write_OUT(out, seq);
        get_v_Quad_RL().write_OUT(out, seq);

        get_symbol_table().write_all_symbols(out, seq);
      }
   else                       // only specified objects
      {
         loop(o, objects.size())
            {
              const NamedObject * obj = lookup_existing_name(objects[o]);
              if (obj == 0)   // not found
                 {
                   COUT << ")OUT: " << objects[o] << " NOT SAVED (not found)"
                        << endl;
                   continue;
                 }

              if (obj->get_Id() == ID_USER_SYMBOL)   // user defined name
                 {
                   const Symbol * sym = lookup_existing_symbol(objects[o]);
                   Assert(sym);
                   sym->write_OUT(out, seq);
                 }
              else                            // distinguished name
                 {
                   const Symbol * sym = obj->get_symbol();
                   if (sym == 0)
                      {
                        COUT << ")OUT: " << objects[o]
                             << " NOT SAVED (not a variable)" << endl;
                        continue;
                      }

                   sym->write_OUT(out, seq);
                 }
            }
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::unmark_all_values()
{
   // unmark user defined symbols
   //
   the_workspace.symbol_table.unmark_all_values();

   // unmark system variables
   //
/// Read/Write System Variable
#define rw_sv_def(x, _str, _txt) the_workspace.v_ ## x.unmark_all_values();
/// Read-Only System Variable
#define ro_sv_def(x, _str, _txt) the_workspace.v_ ## x.unmark_all_values();
#include "SystemVariable.def"
   the_workspace.v_Quad_Quad .unmark_all_values();
   the_workspace.v_Quad_QUOTE.unmark_all_values();

   // unmark token reachable vi SI stack
   //
   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       si->unmark_all_values();

   // unmark token in (failed) ⎕EX functions
   //
   loop(f, the_workspace.expunged_functions.size())
      the_workspace.expunged_functions[f]->unmark_all_values();
}
//────────────────────────────────────────────────────────────────────────────
int
Workspace::show_owners(ostream & out, const Value & value)
{
int count = 0;

   // user defined variabes
   //
   count += the_workspace.symbol_table.show_owners(out, value);

   // system variabes
   //
/// Read/Write System Variable
#define rw_sv_def(x, _str, _txt) count += get_v_ ## x().show_owners(out, value);
/// Read-Only System Variable
#define ro_sv_def(x, _str, _txt) count += get_v_ ## x().show_owners(out, value);
#include "SystemVariable.def"
   count += the_workspace.v_Quad_Quad .show_owners(out, value);
   count += the_workspace.v_Quad_QUOTE.show_owners(out, value);

   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       count += si->show_owners(out, value);

   loop(f, the_workspace.expunged_functions.size())
       {
         char cc[100];
         const long long lf(f);
         SPRINTF(cc, "    ⎕EX[%lld] ", lf);
         count += the_workspace.expunged_functions[f]
                               ->show_owners(cc, out, value);
       }

   return count;
}
//────────────────────────────────────────────────────────────────────────────
int
Workspace::cleanup_expunged(ostream & out, bool & erased)
{
const int ret = the_workspace.expunged_functions.size();

   if (SI_entry_count() > 0)
      {
        out << "SI not cleared (size " << SI_entry_count()
            << "): not deleting ⎕EX'ed functions (try )SIC first)" << endl;
        erased = false;
        return ret;
      }

   while(the_workspace.expunged_functions.size())
       {
         const UserFunction * ufun = the_workspace.expunged_functions.back();
         the_workspace.expunged_functions.pop_back();
         out << "finally deleting " << ufun->get_name() << "...";
         delete ufun;
         out << " OK" << endl;
       }

   erased = true;
   return ret;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::flush_expunged()
{
   if (the_workspace.expunged_functions.size() == 0)   return;
   if (SI_entry_count() > 0)                            return;

   while (the_workspace.expunged_functions.size())
       {
         const UserFunction * ufun = the_workspace.expunged_functions.back();
         the_workspace.expunged_functions.pop_back();
         delete ufun;
       }
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::clear_WS(ostream & out, bool silent)
{
   // remove user-defined commands
   //
   get_user_commands().clear();

   // clear the )COPY_ONCE table
   Command::clear_copy_once_table();

   // clear the SI (pops all localized symbols)
   //
   clear_SI(out);

   // clear the symbol tables
   //
   the_workspace.symbol_table.clear(out);

   // clear the )MORE error info
   //
   more_error().clear();

   // ⎕PW and ⎕TZ shall survive )CLEAR (lrm p. 260);
   //
const APL_Integer pw = the_workspace.v_Quad_PW.current();
const APL_Integer tz = the_workspace.v_Quad_TZ.get_offset();

   // clear the value stacks of read/write system variables...
   //
/// Read/Write System Variable
#define rw_sv_def(x, _str, _txt) get_v_ ## x().clear_vs();
/// Read-Only System Variable
#define ro_sv_def(x, _str, _txt)
#include "SystemVariable.def"

   // at this point all values should have been gone.
   // complain about those that still exist, and remove them.
   //
// Value::erase_all(out);

/// Read/Write System Variable
#define rw_sv_def(x, _str, _txt) \
   { get_v_ ##x().~x();   new (&get_v_ ##x()) x; }
/// Read-Only System Variable
#define ro_sv_def(x, _str, _txt)
#include "SystemVariable.def"

   get_v_Quad_RL().reset_seed();
   Workspace::set_PW(pw, LOC);
   the_workspace.v_Quad_TZ.set_offset(tz);

   // close open windows in ⎕GTK
   Quad_GTK::close_all_windows();

   // close open files in ⎕FIO
   Quad_FIO::clear();

   Quad_SQL::close_all_connections();

const LibRef_name lib_name(UCS_ASCII_string("CLEAR WS"), true);
   set_WSID(lib_name);
   if (!silent)   out << "CLEAR WS" << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::clear_SI(ostream & out)
{
   // the SI depth limit, if it was cleared when it was reached (Bugs39 #17)
   //
   if (Quad_SYL::si_depth_limit_cleared && Quad_SYL::si_depth_limit == 0)
      {
        Quad_SYL::si_depth_limit = Quad_SYL::si_depth_limit_cleared;
        Quad_SYL::si_depth_limit_cleared = 0;
        Quad_SYL::si_depth_backstop = 0;
      }

   // clear the SI (pops all localized symbols)
   while (SI_top())
      {
        SI_top()->escape();
        pop_SI(LOC);
      }

   // also a parse error at top level (Bugs38 #70)
   StateIndicator::top_level_error.clear_error_code();
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::list_SI(ostream & out, SI_mode mode)
{
   for (const StateIndicator * si = SI_top(); si; si = si->get_parent())
       si->list(out, mode);

   if (mode & SIM_debug)   out << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::save_WS(ostream & out, const LibRef_name & lib_name,
                   bool name_from_WSID)
{
const UTF8_string filename =
      LibPaths::get_filename(lib_name, false, ".xml", 0);

   // don't )SAVE if WS_name differs from wsid and the file exists
   //
   {
     const bool file_exists = access(filename.c_str(), W_OK) == 0;
     if (file_exists)
        {
          // the WSID includes the library (LRM p. 460), so the libraries
          // must be the same as well (Bugs37 #24). LIB_NONE is library 0.
          //
          const LibRef lib_cmd  = lib_name.get_libref() == LIB_NONE
                                ? LIB0 : lib_name.get_libref();
          const LibRef lib_wsid = the_workspace.WS_id.get_libref() == LIB_NONE
                                ? LIB0 : the_workspace.WS_id.get_libref();
          if (lib_cmd != lib_wsid ||
              lib_name.get_name()
                      .compare(the_workspace.WS_id.get_name()) != COMP_EQ)
             {
               // names differ. Complain.
               //
               UCS_string wsid;
               if (lib_wsid != LIB0)   wsid << int(lib_wsid) << " ";
               wsid << the_workspace.WS_id.get_name();
               out << "NOT SAVED, THIS WS IS " << wsid << endl;
    
               UCS_string & more = MORE_ERROR() <<
                  "the workspace was not saved because"
                  " the workspace name '" << wsid << "' according\n"
                  "   to )WSID does not match the name '" << lib_name.get_name()
               << "' in the )SAVE command, AND the\n"
                  "   workspace file " << filename << " already exists.\n"
                  "   Use )WSID ";
               if (lib_cmd != LIB0)   more << int(lib_cmd) << " ";
               more << lib_name.get_name() << " first.";
               return;
             }
        }
   }

   // Warn if the )SI stack is not clean.  Suppress when the only entry is
   // the immediate ⍎ context that invoked )SAVE (workspace was effectively
   // clean before ⍎ was typed).
   //
   if (the_workspace.SI_entry_count() > 1 ||
       (the_workspace.SI_entry_count() == 1 &&
        the_workspace.SI_top()->get_executable()->get_exec_ufun()))
      {
        CERR << "WARNING: )SAVEing a workspace whose )SI stack is not clear."
             << endl;
      }

   if (UserPreferences::uprefs.backup_before_save &&
       backup_existing_file(filename.c_str()))
      {
        COUT << "NOT SAVED: COULD NOT CREATE BACKUP FILE "
             << filename << endl;
        return;
      }

   // at this point it is OK to rename and save the workspace...
   //
   // the active workspace assumes the library AND name given in the
   // )SAVE command (LRM p.451). Set it BEFORE the archive is written, so
   // that the file records the new )WSID, and restore it if the )SAVE
   // fails (Bugs35 #61, #62).
   //
const LibRef_name old_WS_id = the_workspace.WS_id;
   if (!name_from_WSID)   // otherwise lib_name IS the )WSID
      the_workspace.WS_id = LibRef_name(lib_name.get_libref(),
                                        lib_name.get_name());

   Log(LOG_archive)   CERR << "constructing XML_Saving_Archive." << endl;
XML_Saving_Archive ar(out, CERR, filename.c_str());

   // print time and date to COUT
   //
   if (!ar.saved_OK())   the_workspace.WS_id = old_WS_id;

   if (ar.saved_OK())
      {
        get_v_Quad_TZ().print_timestamp(out, now());
        if (name_from_WSID)   out << " " << the_workspace.WS_id.get_name();
        out << endl;
      }
   else
      {
        COUT << "NOT SAVED";   // no endl: the . follows (Bugs37 #80)
        if ((!name_from_WSID) &&
            (lib_name.get_name() != the_workspace.WS_id.get_name()))
           {
             COUT << " ( and WSID not changed)";
           }
        COUT << "." << endl;
      }
}
//────────────────────────────────────────────────────────────────────────────
bool
Workspace::backup_existing_file(const char * filename)
{
   // 1. if file 'filename' does not exist then no backup is needed.
   //
   if (access(filename, F_OK) != 0)   return false;   // OK

   // 1a. only a regular (writable) file is replaced. A directory (or a
   //     read-only file) was silently renamed to .bak (Bugs39 #75)
   //
   {
     struct stat st;
     if (stat(filename, &st) == 0 && !S_ISREG(st.st_mode))
        {
          CERR << filename << " is a directory (or some other non-file), "
                  "not a GNU APL workspace file" << endl;
          return true;   // error
        }
     if (access(filename, W_OK) != 0)
        {
          CERR << "workspace file " << filename << " is not writable"
               << endl;
          return true;   // error
        }
   }

UTF8_string backup_filename = filename;
   backup_filename << ".bak";

   // 2. if backup file exists then remove it...
   //
   if (access(backup_filename.c_str(), F_OK) == 0)   // backup exists
      {
        const int err = unlink(backup_filename.c_str());
        if (err)
           {
             CERR << "Could not remove backup file " << backup_filename
                  << ": " << strerror(errno) << endl;
             return true;   // error
           }

         if (access(backup_filename.c_str(), F_OK) == 0)   // still exists
            {
             CERR << "Could not remove backup file " << backup_filename << endl;
             return true;   // error
            }
      }

   // 3. rename file to file.bak
   //
const int err = rename(filename, backup_filename.c_str());
   if (err)   // rename failed
      {
        CERR << "Could not rename file " << filename
             << " to " << backup_filename
             << ": " << strerror(errno) << endl;
        return true;   // error
      }

   if (access(filename, F_OK) == 0)   // file still exists
      {
        CERR << "Could not rename file " << filename
             << " to " << backup_filename << endl;
        return true;   // error
      }

   return false; // OK
}
//────────────────────────────────────────────────────────────────────────────
/// the trailing comment written by write_DUMP_checksum() / looked for by
/// verify_DUMP_checksum()
static const char * const DUMP_checksum_marker = "\n⍝ checksum: crc32=";

/// normalize )DUMP'ed (.apl) file content for checksumming: unlike the XML
/// case (Archive.cc, XML_Archive::normalize_for_checksum()), a )DUMP file
/// is APL source, so the normalization is narrower and specific to APL
/// source text: strip a leading 6-blank command-prompt prefix (present if
/// the file was pasted back from an interactive session -- APL ignores
/// leading blanks on an input line, so this makes no difference), and
/// trailing blanks/tabs (likewise invisible to APL). Anything else,
/// including other leading whitespace (e.g. function body indentation),
/// is kept as-is.
static string
normalize_for_DUMP_checksum(const char * data, size_t len)
{
string result;
   result.reserve(len);

size_t line_start = 0;
   for (;;)
       {
         size_t line_end = line_start;
         while (line_end < len && data[line_end] != '\n'
                                && data[line_end] != '\r')   ++line_end;

         size_t s = line_start;
         size_t e = line_end;
         if ((e - s) >= 6 && !memcmp(data + s, "      ", 6))   s += 6;
         while (e > s && (data[e-1] == ' ' || data[e-1] == '\t'))   --e;

         result.append(data + s, e - s);

         if (line_end >= len)   break;

         line_start = line_end + 1;
         if (data[line_end] == '\r' && line_start < len
                                     && data[line_start] == '\n')
            ++line_start;
       }

   return result;
}
//────────────────────────────────────────────────────────────────────────────
/// append a trailing "⍝ checksum: crc32=XXXXXXXX" comment to a freshly
/// written )DUMP file \b filename (already flushed/closed content in
/// \b outf, more to be written to \b outf after this call returns).
static void
write_DUMP_checksum(ofstream & outf, const char * filename)
{
   outf.flush();
ifstream in(filename, ifstream::binary);
   if (!in.is_open())   return;
const string content((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
const string normalized = normalize_for_DUMP_checksum(content.data(),
                                                       content.size());
const uint32_t crc = apl_crc::crc32(normalized.data(), normalized.size());
char cc[10];
   SPRINTF(cc, "%8.8X", crc);
   outf << "⍝ checksum: crc32=" << cc << endl;
}
//────────────────────────────────────────────────────────────────────────────
/// outcome of get_DUMP_checksum_status()
enum DUMP_ChecksumStatus
   {
     DCS_NO_FILE,       ///< file could not be opened
     DCS_NO_CHECKSUM,   ///< no checksum comment (e.g. an older file)
     DCS_OK,            ///< checksum present and matching
     DCS_MISMATCH,      ///< checksum present but not matching
   };

/// compute the checksum status of a )DUMP file \b filename; \b stored_crc
/// and \b computed_crc are only set for DCS_OK and DCS_MISMATCH.
static DUMP_ChecksumStatus
get_DUMP_checksum_status(const UTF8_string & filename, uint32_t & stored_crc,
                         uint32_t & computed_crc)
{
ifstream in(filename.c_str(), ifstream::binary);
   if (!in.is_open())   return DCS_NO_FILE;
const string content((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());

const size_t marker_pos = content.rfind(DUMP_checksum_marker);
   if (marker_pos == string::npos)   return DCS_NO_CHECKSUM;

const size_t crc_pos = marker_pos + strlen(DUMP_checksum_marker);
   if (sscanf(content.c_str() + crc_pos, "%8X", &stored_crc) != 1)
      return DCS_NO_CHECKSUM;

const string normalized = normalize_for_DUMP_checksum(content.data(),
                                                       marker_pos + 1);
   computed_crc = apl_crc::crc32(normalized.data(), normalized.size());

   return (computed_crc == stored_crc) ? DCS_OK : DCS_MISMATCH;
}
//────────────────────────────────────────────────────────────────────────────
/// verify the trailing checksum comment (if any) of a )DUMP file \b
/// filename read via )LOAD or )COPY; print a WARNING (but do not prevent
/// loading) on mismatch. Silently do nothing if there is no checksum
/// comment (e.g. a file written before this feature existed, or one not
/// written by GNU APL at all).
static void
verify_DUMP_checksum(const UTF8_string & filename)
{
uint32_t stored_crc = 0;
uint32_t computed_crc = 0;
   if (get_DUMP_checksum_status(filename, stored_crc, computed_crc)
       != DCS_MISMATCH)   return;

   CERR << "WARNING: checksum mismatch in workspace file " << filename
        << endl
        << "         (stored crc32=" << HEX8(stored_crc)
        << ", computed crc32=" << HEX8(computed_crc) << ")." << endl
        << "         The file may have been edited outside of GNU APL. "
           "Loading it anyway." << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::check_DUMP_checksum(ostream & out, const UTF8_string & filename)
{
uint32_t stored_crc = 0;
uint32_t computed_crc = 0;
   switch (get_DUMP_checksum_status(filename, stored_crc, computed_crc))
      {
        case DCS_NO_FILE:   // caller is expected to check existence first
             break;

        case DCS_NO_CHECKSUM:
             out << "WARNING - " << filename
                 << ": no checksum (old workspace)" << endl;
             break;

        case DCS_OK:
             out << "OK      - " << filename << ": checksum OK" << endl;
             break;

        case DCS_MISMATCH:
             out << "WARNING - " << filename
                 << ": checksum mismatch (stored crc32=" << HEX8(stored_crc)
                 << ", computed crc32=" << HEX8(computed_crc) << ")" << endl;
             break;
      }
}
//────────────────────────────────────────────────────────────────────────────
void
Workspace::load_DUMP(ostream & out, const UTF8_string & filename, int fd,
                     LX_mode with_LX, bool silent,
                     UCS_string_vector * object_filter, bool protection)
{
   Log(LOG_command_IN)
      CERR << "loading )DUMP file " << filename << "..." << endl;

   verify_DUMP_checksum(filename);

   {
     struct stat st;
     fstat(fd, &st);
     const APL_time_us when = 1000000ULL * st.st_mtime;
     Workspace::get_v_Quad_TZ().print_timestamp(out << "DUMPED ", when) << endl;
   }

   // make sure that filename is not already open (which would indicate
   // )COPY recursion
   //
   loop(f, InputFile::files_todo.size())
      {
        if (filename == InputFile::files_todo[f].filename)   // same filename
           {
             CERR << "*** NOT COPIED. )COPY " << filename
                  << " would cause an infinite recursion." << endl;
             return;
           }
      }

FILE * file = fdopen(fd, "r");

InputFile fam(filename, file, false, false, true, with_LX);
   if (object_filter)   // therefore )COPY or )PCOPY, not )LOAD
      {
        loop(o, object_filter->size())
            fam.copy_filter.add_filter_object((*object_filter)[o]);
        fam.copy_filter.set_protection(protection);
        fam.copy_filter.set_copying();
        fam.set_COPY();
        ++Bif_F1_EXECUTE::copy_pending;
      }
   else                 // )LOAD: keep the session variables (Bugs38 #23)
      {
        fam.copy_filter.set_loading();
      }
   InputFile::files_todo.insert(InputFile::files_todo.begin(), fam);
}
//────────────────────────────────────────────────────────────────────────────
/// a streambuf that escapes certain HTML characters
class HTML_streambuf : public streambuf
{
public:
   /// constructor
   HTML_streambuf(ofstream & outf)
   : out_file(outf)
   {}

   /// overloaded streambuf::overflow()
   virtual int overflow(int c)
      {
        switch(c & 0xFF)
           {
              case '#':  out_file << "&#35;";   break;
              case '%':  out_file << "&#37;";   break;
              case '&':  out_file << "&#38;";   break;
              case '<':  out_file << "&lt;";    break;
              case '>':  out_file << "&gt;";    break;
              default:   out_file << char(c & 0xFF);
           }
        return 0;
      }

protected:
   /// the output file
   ofstream & out_file;
};

/// a stream that escapes certain HTML characters
class HTML_stream : public ostream
{
public:
   /// constructor
   HTML_stream(HTML_streambuf * html_out)
   : ostream(html_out)
   {}
};
//────────────────────────────────────────────────────────────────────────────
void
Workspace::dump_WS(ostream & out, const LibRef_name & lib_name,
                   bool html, bool silent)
{
   // )DUMP
   // )DUMP WS_name
   // )DUMP libnum WS_name

const char * extension = html ? ".html" : ".apl";
UTF8_string filename = LibPaths::get_filename(lib_name, false, extension, 0);
   if (lib_name.get_name().compare(UCS_ASCII_string("CLEAR WS")) == COMP_EQ)
      {
        // don't dump CLEAR WS
        //
        COUT << "NOT DUMPED: THIS WS IS " << lib_name.get_name() << endl;
        MORE_ERROR() <<
        "the workspace was not dumped because 'CLEAR WS' is a special\n"
        "workspace name that cannot be dumped. Use )WSID <name> first.";
        return;
      }

   if (UserPreferences::uprefs.backup_before_save &&
       backup_existing_file(filename.c_str()))
      {
        COUT << "NOT DUMPED: COULD NOT CREATE BACKUP FILE "
             << filename << endl;
        return;
      }

ofstream outf(filename.c_str(), ofstream::out);

   if (!outf.is_open())   // open failed
      {
        CERR << "Unable to )DUMP workspace '" << lib_name.get_name()
             << "': " << strerror(errno) << "." << endl
             << "    NOTE: filename: " << filename << endl;
        return;
      }

HTML_streambuf hout_buf(outf);
HTML_stream hout(&hout_buf);
ostream * sout = &outf;
   if (html)   sout = &hout;

   // print header line, workspace name, time, and date to outf
   //
const APL_time_us offset = get_v_Quad_TZ().get_offset();
const APL_time_us gmt = now();
const YMDhmsu time(gmt + 1000000*offset);
   {
     if (html)
        {
          outf <<
"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\""               << endl <<
"                      \"http://www.w3.org/TR/html4/strict.dtd\">"  << endl <<
"<html>"                                                            << endl <<
"  <head>"                                                          << endl <<
"    <title>" << lib_name.get_name() << ".apl</title> "             << endl <<
"    <meta http-equiv=\"content-type\" "                            << endl <<
"          content=\"text/html; charset=UTF-8\">"                   << endl <<
"    <meta name=\"author\" content=\"??????\">"                     << endl <<
"    <meta name=\"copyright\" content=\"&copy; " << time.year
                                                 <<" by ??????\">"  << endl <<
"    <meta name=\"date\" content=\"" << time.year << "-"
                                     << time.month << "-"
                                     << time.day << "\">"           << endl <<
"    <meta name=\"description\""                                    << endl <<
"          content=\"??????\">"                                     << endl <<
"    <meta name=\"keywords\" lang=\"en\""                           << endl <<
"          content=\"??????, APL, GNU\">"                           << endl <<
" </head>"                                                          << endl <<
" <body><pre>"                                                      << endl <<
"⍝"                                                                 << endl <<
"⍝ Author:      ??????"                                             << endl <<
"⍝ Date:        " << time.year << "-"
                  << time.month << "-"
                  << time.day                                       << endl <<
"⍝ Copyright:   Copyright © " << time.year << " by ??????"        << endl <<
"⍝ License:     GPL see http://www.gnu.org/licenses/gpl-3.0.en.html"<< endl <<
"⍝ Support email: ??????@??????"                                    << endl <<
"⍝ Portability:   L3 (GNU APL)"                                     << endl <<
"⍝"                                                                 << endl <<
"⍝ Purpose:"                                                        << endl <<
"⍝ ??????"                                                          << endl <<
"⍝"                                                                 << endl <<
"⍝ Description:"                                                    << endl <<
"⍝ ??????"                                                          << endl <<
"⍝"                                                                 << endl <<
                                                                       endl;
        }
     else   // .apl
        {
          outf << "#!" << LibPaths::get_APL_bin_path()
               << "/" << LibPaths::get_APL_bin_name()
               << " --script" << endl;
        }

     *sout <<
" ⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝\n"
"⍝                                                                    ⍝\n"
"⍝ " << setw(36) << lib_name.get_name() << " ";
     get_v_Quad_TZ().print_timestamp(*sout, gmt)                 << " ⍝\n"
"⍝                                                                    ⍝\n"
" ⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝⍝\n";

     *sout << endl;
   }

int function_count = 0;
int variable_count = 0;
   the_workspace.symbol_table.dump(*sout, function_count, variable_count);
   the_workspace.dump_commands(*sout);

   // system variables
   //
/// Read/Write System Variable
#define ro_sv_def(x, _str, _txt)
/// Read-Only System Variable
// ⎕L, ⎕R, ⎕X, ⎕LO, and ⎕RO belong to the SI, which is not dumped
// (Bugs38 #115)
#define rw_sv_def(x, _str, _txt) if (ID_ ## x != ID_Quad_SYL &&   \
                                     ID_ ## x != ID_Quad_L   &&   \
                                     ID_ ## x != ID_Quad_R   &&   \
                                     ID_ ## x != ID_Quad_LO  &&   \
                                     ID_ ## x != ID_Quad_RO  &&   \
                                     ID_ ## x != ID_Quad_X)       \
   { get_v_ ## x().dump(*sout);   ++variable_count; }
#include "SystemVariable.def"

   // the )SI (if any), see Quad_CR::dump_SI()
   //
   if (!html)   Quad_CR::dump_SI(outf);

   // the WSID, which )LOAD restores only if the lines above were loaded
   // (and )COPY ignores, see InputFile::COPY_filter::check_filter()).
   // Bugs41 #38.
   //
   // A CLEAR WS has no WSID: then the name of the )DUMP command, so that
   // )LOAD gives the dumped workspace that name, including its directory
   // (Bugs41 #38 residue)
   //
   if (!html)
      {
        const LibRef_name & id = is_CLEAR_WS() ? lib_name
                                               : the_workspace.WS_id;
        UCS_string name = id.get_name();
        if (is_CLEAR_WS() && UTF8_string(name).ends_with(".apl"))
           name.resize(name.size() - 4);   // )SAVE adds .xml, )DUMP .apl
        outf << ")WSID ";
        const LibRef lib = id.get_libref();
        if (lib != LIB_NONE && !(is_CLEAR_WS() && lib == LIB0))
           outf << lib << " ";
        outf << name << endl << endl;
      }

   if (html)   outf << endl << "⍝ EOF </pre></body></html>" << endl;
   else        write_DUMP_checksum(outf, filename.c_str());

   if (silent)
      {
        get_v_Quad_TZ().print_timestamp(out, gmt) << endl;
      }
   else
      {
        out << "DUMPED WORKSPACE '" << lib_name.get_name() << "'" << endl
            << " TO FILE '" << filename << "'" << endl
            << " (" << function_count << " FUNCTIONS, " << variable_count
            << " VARIABLES)" << endl;
      }
}
//════════════════════════════════════════════════════════════════════════════
void
Workspace::dump_commands(ostream & out)
{
const vector<Command::user_command> & cmds = get_user_commands();

   loop(c, cmds.size())
       {
         out << "]USERCMD " << cmds[c].prefix << " " << cmds[c].apl_function
             << " " << cmds[c].mode << endl;
       }

   if (cmds.size())   out << endl;
}
//════════════════════════════════════════════════════════════════════════════
// )LOAD WS, set ⎕LX of loaded WS on success
void
Workspace::load_WS(ostream & out, ostream & err, const LibRef_name & lib_name,
                   UCS_string & quad_lx, bool silent)
{
   // )LOAD WS_name                              WS_name /absolute or relative
   // )LOAD libnum WS_name                       WS_name relative
   //
   if (UTF8_string(lib_name.get_name()).ends_with(".bak"))
      {
        out << "BAD COMMAND+" << endl;
        MORE_ERROR() << lib_name.get_name() <<
        " is a backup file! You need to rename it before it can be )LOADed";
        return;
      }

const UTF8_string filename = LibPaths::get_filename(lib_name, true,
                                                    ".xml", ".apl");

int dump_fd = -1;
XML_Loading_Archive in(out, err, filename.c_str(), dump_fd);

   if (dump_fd != -1)   // probably not a WS.xml, assume WS_name.apl
      {
        the_workspace.clear_WS(out, true);

        Log(LOG_command_IN)   out << "LOADING " << lib_name.get_name()
                                  << " from file '" << filename << "' ..."
                                  << endl;

        load_DUMP(out, filename, dump_fd, do_LX, silent, 0);   // closes dump_fd

        // create a WSID from the filename. )DUMP writes a )WSID command
        // near the end of the file, which restores the dumped WSID (like
        // the wsid= of a .xml file) if the lines before it were loaded
        // (Bugs41 #38). A file dumped by an older GNU APL has no )WSID.
        //
        // Start with the last path component, which may or may not start
        // with a slash
        //
        const char * wsid_start = strrchr(filename.c_str(), '/');
        if (wsid_start == 0)   // no slash (single path component)
           wsid_start = filename.c_str();
        else                   // skip the / of the last (or only) component
           ++wsid_start;
        const char * wsid_end = filename.c_str() + filename.size();

        // ignore the .apl extension (if any)
        //
        if ((wsid_end  - wsid_start) > 4 &&   // long enough
           !strcmp(wsid_end - 4, ".apl"))  wsid_end -= 4;

        const UTF8_string wsid_utf8(wsid_start, wsid_end - wsid_start);
        const UCS_string wsid_ucs(wsid_utf8);
        wsid(out, wsid_ucs, lib_name.get_libref(), true);

        // we can't set ⎕LX because it was not executed yet.
        return;
      }
   else   // WS_name.xml
      {
        if (!in.is_open())   // open failed
           {
             out << ")LOAD " << lib_name.get_name() << " (file " << filename
                 << ") failed: " << strerror(errno) << endl;
             return;
           }

        if (!in.is_valid_format())   // wrong format; diagnostic already
           return;                   // printed by the constructor

        Log(LOG_command_IN)   out << "LOADING " << lib_name.get_name()
                                  << " from file '" << filename << "' ..."
                                  << endl;

        // got open file. We assume that from here on everything will be fine.
        // clear current WS and load it from file
        //
#ifdef cfg_DYNAMIC_LOG_WANTED
        const bool logit = Log_status(LID_archive);
        the_workspace.clear_WS(out, true);
        Log_control(LID_archive, logit);
#else
        the_workspace.clear_WS(out, !LOG_archive);
#endif

        // Bugs28 #99: a corrupt <SI-entry> (e.g. a level="..." that
        // disagrees with its position in the )SI stack -- a
        // hand-edited or otherwise corrupt file) throws out of
        // read_Workspace() rather than silently reconstructing a
        // partial )SI (see the matching Archive.cc comment). Refuse
        // the whole workspace on that: clear back out whatever was
        // already read (symbols/functions are read before the
        // trailing <StateIndicator>, so some may already be in place)
        // instead of leaving an inconsistent, partially-loaded
        // workspace active as if the )LOAD had succeeded.
        //
        try
           {
             in.read_Workspace(silent);
           }
        catch (Error & err)
           {
             // the specific reason (e.g. a bad )SI stack, or a negative
             // shape item (Bugs32 #26)), if the reader gave one
             const UCS_string reason = Workspace::more_error();
             repair_SI_levels();   // Bugs41 #16
             the_workspace.clear_WS(out, true);
             out << ")LOAD " << lib_name.get_name() << " failed: "
                 << Error::error_name(err.get_error_code()) << endl;
             UCS_string & more = MORE_ERROR();
             more.clear();
             // not necessarily corrupt: e.g. an )SI entry of a derived
             // function or lambda that cannot be restored (Bugs35 #43).
             // The reason (if any) follows.
             more << "workspace file " << filename
                  << " could not be loaded; the workspace is CLEAR WS";
             if (reason.size())   more << UNI_LF << reason;
             return;
           }
        catch (...)
           {
             // any other exception (e.g. std::bad_alloc) mid-read must
             // leave a CLEAR WS too, not the half-loaded remains; rethrow
             // so Cmd_WS::cmd_LOAD's own catch(std::bad_alloc&)/catch(...)
             // still run their usual reporting on top of this.
             //
             repair_SI_levels();   // Bugs41 #16
             the_workspace.clear_WS(out, true);
             out << ")LOAD " << lib_name.get_name() << " failed" << endl;
             MORE_ERROR() << "workspace file " << filename
                          << " could not be loaded and was not fully"
                             " read; the workspace is CLEAR WS";
             throw;
           }
      }

   if (Workspace::get_LX().size())  quad_lx = Workspace::get_LX();
}
//────────────────────────────────────────────────────────────────────────────
//────────────────────────────────────────────────────────────────────────────
bool
Workspace::repair_SI_levels()
{
   // count how often each symbol is popped when the )SI is cleared
   //
std::map<Symbol *, int> pops;
   for (StateIndicator * si = SI_top(); si; si = si->get_parent())
       {
         const UserFunction * ufun = si->get_executable()->get_exec_ufun();
         if (ufun == 0)   continue;

         const UserFunction_header & header = ufun->get_header();
         loop(l, header.get_label_count())   ++pops[header.get_label(l).sym];
         loop(l, header.local_var_count())
             ++pops[const_cast<Symbol *>(header.get_local_var(l))];
         if (header.B())    ++pops[header.B()];
         if (header.X())    ++pops[header.X()];
         if (header.RO())   ++pops[header.RO()];
         if (header.LO())   ++pops[header.LO()];
         if (header.A())    ++pops[header.A()];
         if (header.Z())    ++pops[header.Z()];
       }

bool missing = false;
   for (std::map<Symbol *, int>::iterator p = pops.begin();
        p != pops.end(); ++p)
       {
         Symbol & sym = *p->first;
         while (sym.value_stack_size() <= p->second)   // base level + pops
            {
              const ShapeItem size = sym.value_stack_size();
              sym.push();
              if (sym.value_stack_size() == size)   break;   // e.g. ⎕LX
              missing = true;
            }
       }

   return missing;
}
//════════════════════════════════════════════════════════════════════════════
bool
Workspace::copy_WS(ostream & out, ostream & err, const LibRef_name & lib_name,
                   UCS_string_vector & lib_ws_objects, bool protection)
{
   // return true unless the copy has failed (for )COPY_ONCE, Bugs38 #114).
   // A )DUMPed .apl file is only queued here, so its result is not known.

   // )COPY WS_name                              WS_name /absolute or relative
   // )COPY libnum WS_name                       WS_name relative
   // )COPY WS_name objects...                   WS_name /absolute or relative
   // )COPY libnum WS_name objects...            WS_name relative

const UTF8_string filename = LibPaths::get_filename(lib_name, true,
                                                    ".xml", ".apl");
   // open filename. There are three cases:
   //
   // 1. filename.apl (i.e. file was )DUMPed). dump_fd: ≠ -1, in: closed
   // 2. filename.xml (i.e. file was )SAVEd).  dump_fd: = -1, in: open
   // 3. no such file.                         dump_fd: = -1, in: closed
   //
int dump_fd = -1;
XML_Loading_Archive in(out, err, filename.c_str(), dump_fd);
   if (dump_fd != -1)   // case 1: )DUMPed .apl file
      {
        load_DUMP(out, filename, dump_fd, no_LX, false, &lib_ws_objects,
                  protection);
        // load_DUMP closes dump_fd
        return true;
      }

   if (!in.is_open())   // case 3: open failed
      {
        CERR << ")COPY " << lib_name.get_name() << " (file " << filename
             << ") failed: " << strerror(errno) << endl;
        return false;
      }

   if (!in.is_valid_format())   // wrong format; diagnostic already
      return false;            // printed by the constructor

   // case 2: )SAVEd .xml file
   //
   Log(LOG_command_IN)   CERR << "LOADING " << lib_name.get_name()
                              << " from file '" << filename << "' ..." << endl;

   in.set_protection(protection, lib_ws_objects);

   // Unlike )LOAD, )COPY updates the *live* workspace's Symbols directly
   // (see Archive.cc read_Symbol()), one <Symbol> at a time, and there is
   // no CLEAR WS to fall back to if a later, corrupt <Symbol> throws --
   // the user's own, possibly unsaved workspace is what's at stake. Undo
   // every Symbol already overwritten by this )COPY rather than leaving
   // a half-old/half-new mix with no diagnostic. read_vids() (an earlier,
   // read-only pass over the same file) can throw on the same corruption
   // too, so it is covered by the same try as read_Workspace() below.
   //
   // The functions replaced by this )COPY are deleted only after it has
   // succeeded, since a failing )COPY restores them (Bugs39 #10).
   //
   struct deferred_deletes
      {
        deferred_deletes()
           { UserFunction::deferred_deletes = &replaced; }

        ~deferred_deletes()
           {
             UserFunction::deferred_deletes = 0;
             loop(r, replaced.size())   UserFunction::release(replaced[r]);
           }

        std::vector<const UserFunction *> replaced;
      } replaced_functions;

   // the error of a suspended function, which a refused )COPY must not
   // change (Bugs41 #55)
   //
StateIndicator * si_top = Workspace::SI_top();
const Error si_error = StateIndicator::get_error(si_top);

   try
      {
        in.read_vids();
        in.read_Workspace(false);
      }
   catch (Error & err)
      {
        if (si_top == Workspace::SI_top())
           StateIndicator::get_error(si_top) = si_error;

        // the specific reason, if the reader gave one (e.g. Bugs32 #26)
        const UCS_string reason = Workspace::more_error();
        UserFunction::deferred_deletes = 0;
        in.copy_restore_snapshots(replaced_functions.replaced);
        CERR << ")COPY " << lib_name.get_name() << " failed: "
             << Error::error_name(err.get_error_code()) << endl;
        UCS_string & more = MORE_ERROR();
        more.clear();
        more << "workspace file " << filename
             << " could not be copied; )COPY was aborted and every symbol"
                " already copied from it was restored to its"
                " pre-)COPY state";
        if (reason.size())   more << UNI_LF << reason;
        return false;
      }

   return true;
}
//════════════════════════════════════════════════════════════════════════════
void
Workspace::wsid(ostream & out, UCS_string arg, LibRef lib, bool silent)
{
   loop(a, arg.size())
      {
        if (arg[a] <= ' ')
           {
             out << "Bad WS name '" << arg << "'" << endl;
             return;
           }
      }

   if (arg.size() == 0)   // )WSID: inquire workspace name
      {
        out << "IS ";
        if (the_workspace.WS_id.get_libref() != LIB_NONE)
           out << the_workspace.WS_id.get_libref() << " ";
        out << the_workspace.WS_id.get_name() << endl;
      }
   else if (lib == LIB_NONE)     // )WSID wsname (i.e. without libref)
      {
        if (!silent)
           {
             out << "WAS ";
             if (the_workspace.WS_id.get_libref() != LIB_NONE)
                out << the_workspace.WS_id.get_libref()  << " ";
             out << the_workspace.WS_id.get_name() << endl;
           }
        the_workspace.WS_id = LibRef_name(arg, true);
        return;
      }
   else                          // )WSID lib wsname
      {
        if (!silent)
           {
             out << "WAS ";
             if (the_workspace.WS_id.get_libref() != LIB_NONE)
                out << the_workspace.WS_id.get_libref()  << " ";
             out << the_workspace.WS_id.get_name() << endl;
           }

        if (lib < LIB0 || lib > LIB9)
           {
             out << "Bad library reference '" << int(lib) << "'" << endl;
             return;
           }

        the_workspace.WS_id = LibRef_name(lib, arg);
      }
}
//════════════════════════════════════════════════════════════════════════════
/// start a new )MORE error info (overriding the previous one).
UCS_string &
MORE_ERROR()
{
   Workspace::more_error().clear();
   Workspace::more_is_info = false;   // the text of an error (Bugs41 #78)
   return Workspace::more_error();
}
//────────────────────────────────────────────────────────────────────────────
bool Workspace::more_is_info = false;
//════════════════════════════════════════════════════════════════════════════

