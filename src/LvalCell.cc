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

#include "Backtrace.hh"
#include "Error_macros.hh"
#include "LvalCell.hh"
#include "PrintOperator.hh"
#include "UTF8_string.hh"
#include "Value.hh"
#include "ValueHistory.hh"

//════════════════════════════════════════════════════════════════════════════
LvalCell::LvalCell(Cell * target, Value * target_owner)
{
   value.lval = target;
   value.pval.owner = target_owner;
   check_consistency();
}
//────────────────────────────────────────────────────────────────────────────
LvalCell::LvalCell(const LvalCell & other)
{
   value.lval = other.value.lval;
   value.pval.owner = other.value.pval.owner;
   // check_consistency();   supposedly not needed, since other should be OK.
}
//────────────────────────────────────────────────────────────────────────────
PrintBuffer
LvalCell::character_representation(const PrintContext & pctx) const
{
   if (!value.lval)
      {
        UTF8_string utf("(Cell * 0)");
        UCS_string ucs(utf);
        ColInfo ci;
        PrintBuffer pb(ucs, ci);
        return pb;
      }

PrintBuffer pb = value.lval->character_representation(pctx);
   pb.pad_l(Unicode('='), 1);
   pb.pad_r(Unicode('='), 1);
   return pb;
}
//────────────────────────────────────────────────────────────────────────────
Cell *
LvalCell::get_lval_value()  const
{
  return value.lval;
}
//────────────────────────────────────────────────────────────────────────────
void
LvalCell::throw_no_owner()
{
   MORE_ERROR() << "selective specification: the selected "
                   "item has no single array that owns it as a "
                   "whole (e.g. it was built by disclosing or "
                   "enlisting more than one differently-shaped "
                   "item, ⊃/∊/¨) and cannot be used as an "
                   "assignment target this way";
   DOMAIN_ERROR;
}
char LvalCell::simple_fill_marker = 0;

//────────────────────────────────────────────────────────────────────────────
Value *
LvalCell::fill_proto_of(const Cell & proto)
{
   if (!proto.is_lval_cell())   return 0;

const Cell * target = proto.get_lval_value();
   if (target == 0)   return proto.get_cell_owner();   // already a fill
   if (target->is_pointer_cell())   return target->get_pointer_value().get();
   return simple_fill();
}
//────────────────────────────────────────────────────────────────────────────
void
LvalCell::check_consistency() const
{
  if (value.lval)                      // valid owner
     {
        // a valid (non-0) target Cell* with a 0 owner means the caller
        // could not determine a single array owning that target -- e.g.
        // Blake McBride, Bugs31 #2/#3: (∊⊃V)←9 / (1⊃∊V)←9, where ⊃/∊
        // disclose/enlist a jagged nested item and the result mixes real
        // LvalCells (each with its own, individually correct owner) with
        // plain fill cells added to pad it rectangular -- there is no one
        // array that owns the whole thing, so callers pass 0. Reject
        // cleanly here (this invariant -- "a real target implies a real
        // owner" -- is exactly what the check below assumes) rather than
        // dereferencing owner==0 a few lines down.
        //
        if (value.pval.owner == 0)   throw_no_owner();

        // a value with LvalCells can never be packed (try_pack() bails on
        // any non-simple cell type), so this fetch never touches cache
        // and C0 is always the real ravel address.
        Cell cache;
        const Cell * C0 = &value.pval.owner->get_cfirst(cache);
        const Cell * CN = C0 + value.pval.owner->nz_element_count();
       if (value.lval < C0 || value.lval >= CN)   // wrong owner
          {
            Q1(C0)
            Q1(value.lval)
            Q1(CN)
            VH_entry::print_history(cerr, *value.pval.owner, LOC);
            Assert(0 && "LvalCell::check_consistency() failed");
            BACKTRACE;
          }
     }
  // else: a fill position, whose owner (if any) is the structure of its
  // fill item (Bugs43 #26)
}
//────────────────────────────────────────────────────────────────────────────
void
LvalCell::init_other(void * other, Value &, const char * loc) const
{
   new (other)  LvalCell(get_lval_value(), get_cell_owner());
}
//════════════════════════════════════════════════════════════════════════════

