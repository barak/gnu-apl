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

#ifndef __COMPLEXCELL_HH_DEFINED__
#define __COMPLEXCELL_HH_DEFINED__

#include "NumericCell.hh"
#include "IntCell.hh"

//════════════════════════════════════════════════════════════════════════════
/**
 A cell containing a single APL complex value. This class essentially
 overloads certain functions in class Cell with complex number specific
 implementations.
 */
/// A cell containing one complex number
class ComplexCell : public NumericCell
{
   friend class IntCell;       // for zC()
   friend class FloatCell;     // for zC()
   friend class NumericCell;   // for zC()
   friend class RealCell;      // for zC()
   friend class Value;         // for zC()

public:
   /// a ÷ b for b ≠ 0 without intermediate overflow or underflow (a
   /// non-finite component if the quotient overflows)
   static APL_Complex divide(APL_Complex a, APL_Complex b);

   /// Construct an complex number cell from a complex number
   /// @param c the complex value to store
   ComplexCell(APL_Complex c);

   /// Construct an complex number cell from real part \b r and imag part \b i.
   /// @param r real part of the complex number
   /// @param i imaginary part of the complex number
   ComplexCell(APL_Float r, APL_Float i);

   /// overloaded Cell::init_other
   /// @param other pointer to uninitialised storage for the new cell
   /// @param cell_owner APL value that owns the new cell
   /// @param loc caller location for diagnostics
   virtual void init_other(void * other, Value & cell_owner, const char * loc)
      const { new (other)   ComplexCell(value.cval[0], value.cval[1]); }

   /// overloaded Cell::is_complex_cell().
   virtual bool is_complex_cell() const   { return true; }

   /// Overloaded Cell::is_finite().
   virtual bool is_finite() const
      { return isfinite(value.cval[0]) && isfinite(value.cval[1]); }

   /// overloaded Cell::greater().
   /// @param other cell to compare against
   virtual bool greater(const Cell & other) const;

   /// overloaded Cell::equal().
   /// @param other cell to compare against
   /// @param qct comparison tolerance (⎕CT)
   virtual bool equal(const Cell & other, double qct) const;

   /// overloaded Cell::compare()
   /// @param other cell to compare against
   virtual Comp_result compare(const Cell & other) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_ceiling(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_conjugate(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_direction(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_exponential(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_factorial(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_floor(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_magnitude(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_nat_log(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_negative(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_pi_times(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_pi_times_inverse(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_reciprocal(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_roll(Cell * Z) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_add(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_subtract(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_divide(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell (the base)
   virtual ErrorCode bif_logarithm(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_multiply(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell (the base)
   virtual ErrorCode bif_power(Cell * Z, const Cell * A) const;

  /// Overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_maximum(Cell * Z, const Cell * A) const;

  /// Overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_minimum(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell (the modulus)
   virtual ErrorCode bif_residue(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell (circle function selector)
   virtual ErrorCode bif_circle_fun(Cell * Z, const Cell * A) const;

   /// overloaded from the corresponding Cell:: function (see class Cell).
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell (circle function selector)
   virtual ErrorCode bif_circle_fun_inverse(Cell * Z, const Cell * A) const;

   /// the Quad_CR representation of this cell.
   /// @param pctx print context controlling formatting
   virtual PrintBuffer character_representation(const PrintContext &pctx) const;

   /// return true iff the real part of this cell needs scaling (exponential
   /// format) in pctx (the imaginary part is scaled independently).
   /// @param pctx print context controlling formatting
   virtual bool need_scaling(const PrintContext &pctx) const;

   /// which parts of a complex number are displayed
   enum Displayed_parts
      {
        DP_BOTH = 0,   ///< real and imaginary part
        DP_REAL = 1,   ///< real part only
        DP_IMAG = 2,   ///< imaginary part only
      };

   /// the parts of real J imag that are displayed according to the
   /// exponent rule of lrm p. 13 (but not is_near_real())
   /// @param real the real part
   /// @param imag the imaginary part
   /// @param quad_PP the print precision
   static Displayed_parts exponent_rule(APL_Float real, APL_Float imag,
                                        int quad_PP);

   /// overloaded Cell::bif_add_inverse()
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_add_inverse(Cell * Z, const Cell * A) const;

   /// overloaded Cell::bif_multiply_inverse()
   /// @param Z uninitialised result cell to be filled in
   /// @param A left argument cell
   virtual ErrorCode bif_multiply_inverse(Cell * Z, const Cell * A) const;

   /// the square of the magnitude of aJb (= a² + b²)
   APL_Float mag2() const
      { return value.cval[0] * value.cval[0] + value.cval[1] * value.cval[1]; }

   /// the square of the magnitude (a² + b² for aJb)
   /// @param A complex number whose magnitude squared is computed
   static APL_Float mag2(APL_Complex A)
      { return A.real() * A.real() + A.imag() * A.imag(); }

   /// the lanczos approximation for gamma(x + iy)
   /// @param x real part of the argument
   /// @param y imaginary part of the argument
   static APL_Complex gamma(APL_Float x, const APL_Float & y);

   /// like gamma(), but return a non-finite result instead of a DOMAIN ERROR
   static APL_Complex gamma_nothrow(APL_Float x, const APL_Float & y);

   /// ln gamma(x + iy) (for x + iy whose gamma overflows)
   static APL_Complex log_gamma(APL_Float x, APL_Float y);

   /// compute circle function \b fun
   /// @param Z uninitialised result cell to be filled in
   /// @param fun circle function selector (APL left argument to ○)
   /// @param b right argument as complex number
   static ErrorCode do_bif_circle_fun(Cell * Z, APL_Integer fun, APL_Complex b);

#ifndef __LIBAPL__
 protected:   // public: in libapl.cc
#endif // __LIBAPL__

   /// initialize the (un-initialized) Cell *Z to complex r + ij
   /// @param Z uninitialised cell to construct in place
   /// @param r real part of the complex number
   /// @param j imaginary part of the complex number
   static ErrorCode zC(Cell * Z, APL_Float r, APL_Float j)
      { new (Z) ComplexCell(r, j);   return E_NO_ERROR; }

protected:
   /// initialize the (un-initialized) Cell *Z to complex cpx
   /// @param Z uninitialised cell to construct in place
   /// @param cpx complex value to store
   static ErrorCode zC(Cell * Z, APL_Complex cpx)
      { new (Z) ComplexCell(cpx);   return E_NO_ERROR; }

   /// return the complex value of \b this cell
   APL_Complex cval() const
      { return APL_Complex(value.cval[0], value.cval[1]); }

   /// 1.0
   static APL_Complex ONE()       { return APL_Complex(1, 0); }

   /// i
   static APL_Complex PLUS_i()   { return APL_Complex(0, 1); }

   /// -i
   static APL_Complex MINUS_i()   { return APL_Complex(0, -1); }

   /// overloaded Cell::get_cell_type().
   virtual CellType get_cell_type() const
      { return CT_COMPLEX; }

   /// overloaded Cell::get_real_value().
   virtual APL_Float get_real_value() const;

   /// overloaded Cell::get_imag_value().
   virtual APL_Float get_imag_value() const;

   /// overloaded Cell::get_complex_value()
   virtual APL_Complex get_complex_value() const   { return cval(); }

   /// overloaded Cell::get_near_bool()
   virtual bool get_near_bool()  const;

   /// overloaded Cell::get_near_int()
   virtual APL_Integer get_near_int()  const;

   /// overloaded Cell::get_checked_near_int()
   virtual APL_Integer get_checked_near_int()  const
      {
        if (value.cval[0] < 0.0)   return APL_Integer(value.cval[0] - 0.3);
        else                       return APL_Integer(value.cval[0] + 0.3);
      }

   /// overloaded Cell::is_near_int()
   virtual bool is_near_int() const;

   /// overloaded Cell::is_near_int64_t()
   virtual bool is_near_int64_t() const;

   /// overloaded Cell::bif_near_int64_t()
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_near_int64_t(Cell * Z) const;

   /// overloaded Cell::bif_within_quad_CT()
   /// @param Z uninitialised result cell to be filled in
   virtual ErrorCode bif_within_quad_CT(Cell * Z) const;

   /// overloaded Cell::is_near_zero()
   virtual bool is_near_zero() const;

   /// overloaded Cell::is_near_one()
   virtual bool is_near_one() const;

   /// overloaded Cell::is_near_real()
   virtual bool is_near_real() const;

   /// overloaded Cell::get_classname()
   virtual const char * get_classname() const   { return "ComplexCell"; }

   /// overloaded Cell::CDR_size()
   virtual int CDR_size() const
      { return 16; }

   // ── bif_XXX_cc / _ci / _c workers (moved from NumericCell) ──────────────
   static ErrorCode bif_add_cc(Cell * Z, APL_Complex a, APL_Complex b);
   static ErrorCode bif_subtract_cc(Cell * Z, APL_Complex a, APL_Complex b);
   static ErrorCode bif_multiply_cc(Cell * Z, APL_Complex a, APL_Complex b);
   static ErrorCode bif_divide_cc(Cell * Z, APL_Complex a, APL_Complex b);

   static ErrorCode bif_power_ci(Cell * Z, APL_Complex a, APL_Integer b);
   static ErrorCode bif_power_cc(Cell * Z, APL_Complex a, APL_Complex b);
   static ErrorCode bif_logarithm_cc(Cell * Z, APL_Complex a, APL_Complex b);
   /// return true if \b b is tolerantly equal to the non-zero Gaussian
   /// integer \b N (Bugs40 #30)
   static bool gaussian_near(APL_Complex b, double qct, APL_Complex & N);

   /// Z←A⌈B (if max) or Z←A⌊B (if not) for a complex A or B
   static ErrorCode max_min_cc(Cell * Z, const Cell & A, const Cell & B,
                               bool max);
   static ErrorCode bif_residue_cc(Cell * Z, APL_Complex a, APL_Complex b);
   static ErrorCode bif_circle_fun_c(Cell * Z, APL_Integer fun, APL_Complex b);
   static ErrorCode bif_circle_fun_inverse_c(Cell * Z, APL_Integer fun,
                                             APL_Complex b);

   static ErrorCode bif_ceiling_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_floor_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_conjugate_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_direction_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_exponential_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_factorial_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_magnitude_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_nat_log_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_negative_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_pi_times_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_pi_times_inverse_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_reciprocal_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_roll_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_near_int64_t_c(Cell * Z, APL_Complex b);
   static ErrorCode bif_within_quad_CT_c(Cell * Z, APL_Complex b);

   // ── zV factory: create best-fit cell (int/float/complex) ────────────────
   static ErrorCode zV(Cell * Z, APL_Float flt);
   static ErrorCode zV(Cell * Z, APL_Complex cpx);
   static ErrorCode zV(Cell * Z, APL_Float real, APL_Float imag);
};
//════════════════════════════════════════════════════════════════════════════

#endif // __COMPLEXCELL_HH_DEFINED__
