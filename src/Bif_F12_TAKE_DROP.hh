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

#ifndef __BIF_F12_TAKE_DROP_HH_DEFINED__
#define __BIF_F12_TAKE_DROP_HH_DEFINED__

#include "Common.hh"
#include "PrimitiveFunction.hh"

//════════════════════════════════════════════════════════════════════════════
/** primitive functions Take and First */
/// The class implementing ↑
class Bif_F12_TAKE : public NonscalarFunction_default_identity
{
public:
   /// Constructor
   Bif_F12_TAKE()
   : NonscalarFunction_default_identity(TOK_F12_TAKE)
   {}

   /// overloaded Function::eval_B()
   /// @param B right argument APL value
   virtual Token eval_B(cValue_R B) const
      { return Token(TOK_APL_VALUE1, first(B));}

   /// overloaded Function::eval_AB()
   /// @param A left argument APL value
   /// @param B right argument APL value
   virtual Token eval_AB(cValue_R A, cValue_R B) const;

   /// overloaded Function::eval_AXB()
   /// @param A left argument APL value
   /// @param X axis specification APL value
   /// @param B right argument APL value
   virtual Token eval_AXB(cValue_R A, cValue_R X, cValue_R B) const;

   /// overloaded Function::eval_XB()
   /// @param X axis specification APL value
   /// @param B right argument APL value
   virtual Token eval_XB(cValue_R X, cValue_R B) const;

   /// overloaded NonscalarFunction_default_identity::eval_identity_fun().
   /// Figure 28 (apl2lrm.txt p.212): the identity item for ↑ is ⊂B.
   virtual Token eval_identity_fun(cValue_R B, sAxis axis) const
      { return enclosed_identity(B, axis); }

   /// overloaded Function::get_selectivity(): monadic ↑ (First) and
   /// dyadic ↑ (Take), with or without axis, all 4 genuinely select
   /// (confirmed empirically for each of the 4 individually).
   virtual Fun_selectivity get_selectivity() const
      { return Fun_selectivity(SEL_MON | SEL_MON_X | SEL_DYA | SEL_DYA_X); }

   /// Take from B according to ravel_A
   /// @param shape_Zi shape of the result
   /// @param B right argument APL value to take from
   /// @param axes bitmap of axes to which the take applies
   static Value_P do_take(const Shape & shape_Zi, const cValue & B,
                          AxesBitmap axes);

   /// Fill Z with B, pad as necessary
   /// @param shape_Zi shape of the result
   /// @param Z_owner result value to fill
   /// @param B source APL value
   /// @param axes bitmap of axes to fill along
   static void fill(const Shape & shape_Zi, Value & Z_owner,
                    const cValue & B, AxesBitmap axes);

   static Bif_F12_TAKE  fun;   ///< Built-in function

   /// ↑B
   /// @param B right argument APL value
   static Value_P first(const cValue & B);

protected:
   /// Take A from B
   /// @param A left argument specifying take counts per axis
   /// @param B right argument APL value to take from
   Token take(Value_P A, Value_P B);
};
//════════════════════════════════════════════════════════════════════════════
/** primitive function drop */
/// The class implementing ↓
class Bif_F12_DROP : public NonscalarFunction
{
public:
   /// Constructor
   Bif_F12_DROP()
   : NonscalarFunction(TOK_F12_DROP)
   {}

   /// overloaded Function::eval_AB()
   /// @param A left argument specifying drop counts per axis
   /// @param B right argument APL value to drop from
   virtual Token eval_AB(cValue_R A, cValue_R B) const;

   /// overloaded Function::eval_AXB()
   /// @param A left argument specifying drop counts per axis
   /// @param X axis specification APL value
   /// @param B right argument APL value to drop from
   virtual Token eval_AXB(cValue_R A, cValue_R X, cValue_R B) const;

   /// overloaded Function::eval_identity_fun(). Figure 28 (apl2lrm.txt
   /// p.212): the identity item for ↓ is B's own prototype, taken as a
   /// bare scalar (unlike ⍴/⍉/↑/, whose identity is ⊂B -- confirmed
   /// against the LRM's own worked example, LanguageVariances.md #19).
   virtual Token eval_identity_fun(cValue_R B, sAxis axis) const
      {
        // one bare-prototype item per position of the axes NOT being
        // reduced (⍴Z ←→ (⍴B) without axis), not a single overall
        // scalar -- same frame fix as enclosed_identity() above, for
        // ↓'s different (bare, not enclosed) per-item value. See
        // Bugs27 #27.
        //
        const Shape shape_Z = B.get_shape().without_axis(axis);
        Cell cache;
        const Cell & proto = B.get_cproto(cache);

        Value_P Z(shape_Z, LOC);
        loop(z, shape_Z.get_volume())   Z->next_ravel_Cell(proto);
        Z->check_value(LOC);
        return Token(TOK_APL_VALUE1, Z);
      }

   /// overloaded Function::get_selectivity(): dyadic ↓ (Drop), with or
   /// without axis, both genuinely select (confirmed empirically for
   /// each individually); there is no monadic ↓.
   virtual Fun_selectivity get_selectivity() const
      { return Fun_selectivity(SEL_DYA | SEL_DYA_X); }

   /// overloaded Function::has_monadic_form(): there is no monadic ↓ at
   /// all (only eval_AB/eval_AXB are implemented; eval_B falls to
   /// Function's phrase_error() default) -- see that method's doc
   /// comment for why this must be reported explicitly.
   virtual bool has_monadic_form() const   { return false; }

   static Bif_F12_DROP  fun;   ///< Built-in function

protected:

};
//════════════════════════════════════════════════════════════════════════════
/// A helper class for Bif_F12_TAKE and Bif_F12_DROP. It implements an iterator
/// that iterates over the indices (as dictated by left argument A) of the
/// right argument B of A↑B or A↓B,
class TakeDropIterator
{
public:
   /// constructor
   /// @param take true for take (↑), false for drop (↓)
   /// @param sh_A shape derived from the left argument A
   /// @param sh_B shape of the right argument B
   TakeDropIterator(bool take, const Shape & sh_A, const Shape & sh_B)
   : ref_B(sh_B),
     current_offset(0),
     outside_B(0),
     has_overtake(false),
     done(false)
      {
        // increase ⍴⍴B if necessary
        //
        ref_B.expand_rank(sh_A.get_rank());

        ShapeItem _weight = 1;
        const bool B_empty = sh_B.get_volume() == 0;
        loop(r, sh_A.get_rank())
            {
              const ShapeItem sA = sh_A.get_rank() == 0
                                 ? 1 : sh_A.get_transposed_shape_item(r);
              const ShapeItem sB = (sh_B.get_rank() == 0 ||
                                    r >= sh_B.get_rank())
                                 ? 1 : sh_B.get_transposed_shape_item(r);

              ShapeItem _from, _to;
              if (take)   // sh_A ↑ B
                 {
                   if (sA < 0)   // take from end
                      {
                        _to   = sB;
                        _from = sB + sA;   // + since sA < 0
                      }
                   else          // take from start
                      {
                        _from = 0;
                        _to   = sA;
                      }

                   if (_from < 0 || _from >= sB)   outside_B |= 1ULL << r;
                   if (_from < 0 || _to >= sB)     has_overtake = true;
                 }
              else        // sh_A ↓ B
                 {
                   if (sA < 0)   // drop from end
                      {
                        _from = 0;
                        _to   = sB + sA;   // + since sA < 0
                      }
                   else          // drop from start
                      {
                        _from = sA;
                        _to   = sB;
                      }

                   if (_from >= _to)   // over-drop
                      {
                        _from = 0;
                        _to   = 0;
                      }
                 }

              Assert(_from <= _to);

              _ftwc & ftwc_r = ftwc[r];
              ftwc_r.from    = _from;
              ftwc_r.to      = _to;
              ftwc_r.weight  = _weight;
              ftwc_r.current = _from;
              current_offset += _from * _weight;

              if (_from == _to)   done = true;   // empty array

              // the weights of an empty B are never used (every position
              // is outside B), and their product may overflow, e.g. for
              // 2 2 2↑0 4E9 4E9⍴0 (Bugs43 #41)
              //
              if (!B_empty)   _weight *= sB;
            }
      }

   /// the work-horse of the iterator
   void operator++()
      {
        loop(r, ref_B.get_rank())
           {
             _ftwc & ftwc_r = ftwc[r];
             ++ftwc_r.current;
              current_offset += ftwc_r.weight;
              if (has_overtake)
                 {
                   if (ftwc_r.current < 0 ||
                       ftwc_r.current >= ref_B.get_transposed_shape_item(r))
                      outside_B |= 1ULL << r;
                   else
                      outside_B &= ~(1ULL << r);
                 }

              if (ftwc_r.current < ftwc_r.to)   return;

              // end of dimension reached: reset this dimension
              // and increment next dimension
              //
              current_offset -= ftwc_r.weight * (ftwc_r.current - ftwc_r.from);
              ftwc_r.current = ftwc_r.from;
              if (has_overtake)
                 {
                   if (ftwc_r.current < 0 ||
                       ftwc_r.current >= ref_B.get_transposed_shape_item(r))
                      outside_B |= 1ULL << r;
                   else
                      outside_B &= ~(1ULL << r);
                 }
           }
        done = true;
      }

   /// return the prototype for an axis
   /// @param axes bitmap of axes whose prototype is requested
   ShapeItem axis_proto(AxesBitmap axes) const;

   /// return true iff this inerator has more items to come.
   bool has_more() const   { return !done; }

   /// return the current offset (if inside B) or else -1.
   ShapeItem operator()() const
      { return outside_B ? -1 : current_offset; }

protected:
   /// shape of the source array
   Shape ref_B;

   /// from / to / weight / current
   struct _ftwc ftwc[MAX_RANK];

   /// the current offset from ↑B
   ShapeItem current_offset;

   /// a bitmask of dimensions with overtake
   ShapeItem outside_B;

   /// true iff over-Take of at least one dimension
   bool has_overtake;

   /// true iff this interator has reached its final item
   bool done;
};
//════════════════════════════════════════════════════════════════════════════
#endif // __BIF_F12_TAKE_DROP_HH_DEFINED__
