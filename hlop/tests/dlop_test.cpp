//  This file is distributed under the BSD 3-Clause License. See LICENSE for details.

#include "dlop.hpp"

#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "lconst.hpp"

class Dlop_test : public ::testing::Test {};

// =========================================================================
// Factory / parsing tests
// =========================================================================
TEST_F(Dlop_test, create_integer) {
  auto a = Dlop::create_integer(42);
  EXPECT_EQ(a->to_just_i64(), 42);
  EXPECT_TRUE(a->is_just_i64());

  auto b = Dlop::create_integer(-7);
  EXPECT_EQ(b->to_just_i64(), -7);
  EXPECT_TRUE(b->is_negative());
}

TEST_F(Dlop_test, create_bool) {
  auto t = Dlop::create_bool(true);
  EXPECT_TRUE(t->is_known_true());
  EXPECT_TRUE(t->is_bool());
  // true is the hardware u1 `1`, NOT all-ones: non-negative, one payload bit.
  EXPECT_EQ(t->to_just_i64(), 1);
  EXPECT_FALSE(t->is_negative());
  EXPECT_EQ(t->get_signed_bits(), 2);
  EXPECT_EQ(t->get_payload_bits(), 1);

  auto f = Dlop::create_bool(false);
  EXPECT_TRUE(f->is_known_false());
  EXPECT_EQ(f->to_just_i64(), 0);
}

TEST_F(Dlop_test, unknown_bool_is_one_unsigned_unknown_bit) {
  auto u = Dlop::unknown_bool();
  EXPECT_TRUE(u->is_bool());
  EXPECT_TRUE(u->has_unknowns());
  EXPECT_FALSE(u->is_negative());
  EXPECT_FALSE(u->is_known_true());
  EXPECT_FALSE(u->is_known_false());
  EXPECT_EQ(u->get_payload_bits(), 1);
}

TEST_F(Dlop_test, lnot_op_is_logical) {
  auto t = Dlop::create_bool(true);
  auto f = Dlop::create_bool(false);
  EXPECT_TRUE(t->lnot_op()->is_known_false());
  EXPECT_TRUE(f->lnot_op()->is_known_true());
  EXPECT_TRUE(t->lnot_op()->is_bool());
  EXPECT_TRUE(f->lnot_op()->lnot_op()->is_known_false());
  // The bitwise form is NOT a logical not on a 0/1 boolean (~1 == -2 is truthy).
  EXPECT_TRUE(t->not_op()->is_known_true());
  // Unknown stays three-valued; an integer operand is `x == 0` (tolg's EQ(x,0)).
  auto u = Dlop::unknown_bool()->lnot_op();
  EXPECT_TRUE(u->is_bool() && u->has_unknowns());
  EXPECT_TRUE(Dlop::create_integer(3)->lnot_op()->is_known_false());
  EXPECT_TRUE(Dlop::create_integer(0)->lnot_op()->is_known_true());
  EXPECT_TRUE(Dlop::create_integer(0)->lnot_op()->is_bool());
  EXPECT_TRUE(Dlop::from_pyrope("0ub1?")->lnot_op()->is_known_false());  // a known 1 bit
  EXPECT_TRUE(Dlop::from_pyrope("0ub0?")->lnot_op()->has_unknowns());
  EXPECT_TRUE(Dlop::create_string("x")->lnot_op()->is_nil());
  EXPECT_TRUE(Dlop::nil()->lnot_op()->is_nil());
}

TEST_F(Dlop_test, logic_ops_keep_boolean_tag) {
  auto t = Dlop::create_bool(true);
  auto f = Dlop::create_bool(false);
  EXPECT_TRUE(t->and_op(*f)->is_bool());
  EXPECT_TRUE(t->and_op(*f)->is_known_false());
  EXPECT_TRUE(t->or_op(*f)->is_bool());
  EXPECT_TRUE(t->or_op(*f)->is_known_true());
  EXPECT_TRUE(t->xor_op(*t)->is_bool());
  EXPECT_TRUE(t->xor_op(*t)->is_known_false());
  EXPECT_EQ(t->or_op(*f)->to_just_i64(), 1);
  // A nil short-circuit keeps the deciding operand's tag.
  EXPECT_TRUE(Dlop::nil()->and_op(*f)->is_bool());
  EXPECT_TRUE(t->or_op(*Dlop::nil())->is_bool());
  // Mixed with an integer the result is an integer.
  EXPECT_TRUE(t->and_op(*Dlop::create_integer(3))->is_integer());
}

TEST_F(Dlop_test, get_payload_bits) {
  EXPECT_EQ(Dlop::create_integer(0)->get_payload_bits(), 0);
  EXPECT_EQ(Dlop::create_integer(1)->get_payload_bits(), 1);
  EXPECT_EQ(Dlop::create_integer(255)->get_payload_bits(), 8);
  EXPECT_EQ(Dlop::create_integer(256)->get_payload_bits(), 9);
  EXPECT_EQ(Dlop::create_integer(-1)->get_payload_bits(), 1);
  EXPECT_EQ(Dlop::create_integer(-8)->get_payload_bits(), 4);
  EXPECT_EQ(Dlop::create_integer(-9)->get_payload_bits(), 5);
  EXPECT_EQ(Dlop::from_pyrope("0ub?")->get_payload_bits(), 1);
  EXPECT_EQ(Dlop::from_pyrope("0ub1?0")->get_payload_bits(), 3);
  EXPECT_EQ(Dlop::from_pyrope("0ub??")->get_payload_bits(), 2);
  EXPECT_EQ(Dlop::create_string("ab")->get_payload_bits(), Dlop::create_string("ab")->get_signed_bits());
}

TEST_F(Dlop_test, hash_is_width_canonical) {
  // A value and its sign-extended wider twin are same_repr-equal, so they must
  // hash equal (constant pools key on hash()).
  auto narrow = Dlop::create_integer(5);
  auto wide   = Dlop::create_integer(5)->add_op(*Dlop::get_mask_value(200))->sub_op(*Dlop::get_mask_value(200));
  ASSERT_TRUE(narrow->same_repr(*wide));
  EXPECT_EQ(narrow->hash(), wide->hash());
  auto nneg = Dlop::create_integer(-5);
  auto wneg = Dlop::create_integer(-5)->add_op(*Dlop::get_mask_value(200))->sub_op(*Dlop::get_mask_value(200));
  ASSERT_TRUE(nneg->same_repr(*wneg));
  EXPECT_EQ(nneg->hash(), wneg->hash());
  EXPECT_NE(narrow->hash(), nneg->hash());
  // A positive value whose top stored bit is set keeps its zero sign word.
  auto big = Dlop::get_mask_value(64);  // 2^64-1: word0 all ones, word1 zero
  EXPECT_FALSE(big->is_negative());
  EXPECT_NE(big->hash(), Dlop::create_integer(-1)->hash());
}

TEST_F(Dlop_test, from_pyrope_decimal) {
  auto a = Dlop::from_pyrope("123");
  EXPECT_EQ(a->to_just_i64(), 123);

  auto b = Dlop::from_pyrope("-456");
  EXPECT_EQ(b->to_just_i64(), -456);
}

TEST_F(Dlop_test, from_pyrope_hex) {
  auto a = Dlop::from_pyrope("0xdeadbeef");
  EXPECT_EQ(a->to_just_i64(), 0xdeadbeef);

  auto b = Dlop::from_pyrope("-0xff");
  EXPECT_EQ(b->to_just_i64(), -0xff);
}

TEST_F(Dlop_test, from_pyrope_binary) {
  auto a = Dlop::from_pyrope("0ub1010");
  EXPECT_EQ(a->to_just_i64(), 10);

  auto sb = Dlop::from_pyrope("0sb1010");
  EXPECT_EQ(sb->to_just_i64(), -6);
}

TEST_F(Dlop_test, from_pyrope_bool) {
  auto t = Dlop::from_pyrope("true");
  EXPECT_TRUE(t->is_known_true());

  auto f = Dlop::from_pyrope("false");
  EXPECT_TRUE(f->is_known_false());
}

TEST_F(Dlop_test, from_pyrope_string) {
  auto s = Dlop::from_pyrope("'hello'");
  EXPECT_TRUE(s->is_string());
  EXPECT_EQ(s->to_string(), "hello");
}

TEST_F(Dlop_test, concat_op_string) {
  // String ++ string is text concat, not numeric bit-concat.
  auto hello = Dlop::from_pyrope("'hello'");
  auto world = Dlop::from_pyrope("' world'");
  auto bang  = Dlop::from_pyrope("'!'");

  auto hw = hello->concat_op(*world);
  EXPECT_TRUE(hw->is_string());
  EXPECT_EQ(hw->to_string(), "hello world");

  auto hwb = hw->concat_op(*bang);
  EXPECT_TRUE(hwb->is_string());
  EXPECT_EQ(hwb->to_string(), "hello world!");

  // Empty-string identity: "" ++ "x" = "x" ; "x" ++ "" = "x".
  auto empty = Dlop::from_pyrope("''");
  EXPECT_TRUE(empty->is_string());
  auto a = empty->concat_op(*hello);
  EXPECT_TRUE(a->is_string());
  EXPECT_EQ(a->to_string(), "hello");
  auto b = hello->concat_op(*empty);
  EXPECT_TRUE(b->is_string());
  EXPECT_EQ(b->to_string(), "hello");
}

TEST_F(Dlop_test, concat_op_string_byte_aligned) {
  // Regression for a get_signed_bits()-vs-byte_count mismatch: `"hello "` packs
  // into 48 bits but get_signed_bits() returns 47 (it reserves a sign bit).
  // Concat must shift by the byte-aligned width, otherwise the second
  // operand's bytes end up offset by one bit and the round-trip via
  // to_string returns garbage. The cases below all have the property
  // that the top byte's MSB is 0, which is where the off-by-one bites.
  struct Case {
    const char* lhs;
    const char* rhs;
    const char* expected;
  };
  for (const auto& [lhs, rhs, expected] : std::vector<Case>{
           {     "'a'",      "'b'",           "ab"},
           {"'hello '",  "'world'",  "hello world"},
           {"'hello '", "'world '", "hello world "},
           {     "' '",      "' '",           "  "},
  }) {
    auto a = Dlop::from_pyrope(lhs);
    auto b = Dlop::from_pyrope(rhs);
    auto c = a->concat_op(*b);
    EXPECT_TRUE(c->is_string()) << lhs << " ++ " << rhs;
    EXPECT_EQ(c->to_string(), expected) << lhs << " ++ " << rhs;
  }
}

TEST_F(Dlop_test, from_pyrope_unsigned_prefix) {
  // `0u<base>...` is explicit-unsigned with a following base selector.
  auto ub = Dlop::from_pyrope("0ub10101");
  EXPECT_FALSE(ub->is_string());
  EXPECT_EQ(ub->to_just_i64(), 0b10101);

  auto ux = Dlop::from_pyrope("0uxFF");
  EXPECT_EQ(ux->to_just_i64(), 0xFF);

  auto uo = Dlop::from_pyrope("0uo17");
  EXPECT_EQ(uo->to_just_i64(), 017);

  auto ud = Dlop::from_pyrope("0ud42");
  EXPECT_EQ(ud->to_just_i64(), 42);
}

TEST_F(Dlop_test, from_pyrope_signed_prefix_every_radix) {
  // Pyrope: every sign letter takes every radix letter. A signed
  // hex/octal/binary literal is a two's-complement bit pattern (4/3/1 bits per
  // digit); `0sd` is the plain decimal value.
  EXPECT_EQ(Dlop::from_pyrope("0sxF")->to_just_i64(), -1);
  EXPECT_EQ(Dlop::from_pyrope("0sx7F")->to_just_i64(), 127);
  EXPECT_EQ(Dlop::from_pyrope("0sx80")->to_just_i64(), -128);
  EXPECT_EQ(Dlop::from_pyrope("0so7")->to_just_i64(), -1);
  EXPECT_EQ(Dlop::from_pyrope("0so17")->to_just_i64(), 15);
  EXPECT_EQ(Dlop::from_pyrope("0sd12")->to_just_i64(), 12);
  EXPECT_EQ(Dlop::from_pyrope("0sb111")->to_just_i64(), -1);
  EXPECT_EQ(Dlop::from_pyrope("-0sxF")->to_just_i64(), 1);
  EXPECT_EQ(Dlop::from_pyrope("0sx_F_F")->to_just_i64(), -1);
  // A sign letter needs a radix letter.
  EXPECT_THROW(Dlop::from_pyrope("0s12"), std::runtime_error);
  EXPECT_THROW(Dlop::from_pyrope("0u12"), std::runtime_error);
  EXPECT_THROW(Dlop::from_pyrope("0so8"), std::runtime_error);
}

TEST_F(Dlop_test, concat_op_integer_unchanged) {
  // Integer ++ integer stays a numeric bit-concat (signed-positive
  // integers carry a leading-zero sign bit; 0ub1010 occupies 5 bits in
  // pyrope, 0ub11 occupies 3 bits, so the concat is (10 << 3) | 3 = 83).
  auto a = Dlop::from_pyrope("0ub1010");
  auto b = Dlop::from_pyrope("0ub11");
  auto c = a->concat_op(*b);
  EXPECT_FALSE(c->is_string());
  EXPECT_EQ(c->to_just_i64(), 83);
}

// ── n-ary concat_op: DECLARED lane widths ───────────────────────────────────
// The binary form above takes each lane's width from its value (get_signed_bits()),
// which is why "0ub1010" occupies 5 bits there. The n-ary form takes the width
// from the caller, so the same values pack into the window the RTL declared.

TEST_F(Dlop_test, concat_op_nary_msb_first) {
  auto a = Dlop::create_integer(-1);
  auto b = Dlop::create_integer(5);

  // concat_op(a, 3, b, 5) == (a << 5) | b, with a masked into its 3-bit window
  auto r = Dlop::concat_op(a, 3, b, 5);
  EXPECT_EQ(r->to_just_i64(), 0b111'00101);
  EXPECT_FALSE(r->is_negative());      // the result is always non-negative
  EXPECT_EQ(r->get_signed_bits(), 9);  // 8 lane bits + sign slot

  // Lane order is the operand order.
  EXPECT_EQ(Dlop::concat_op(b, 5, a, 3)->to_just_i64(), 0b00101'111);

  // The spelling does not matter: values, spool_ptrs, span, initializer_list.
  EXPECT_TRUE(Dlop::concat_op(*a, 3, *b, 5)->is_known_eq(*r));
  EXPECT_TRUE(Dlop::concat_op({
                                  {a.get(), 3},
                                  {b.get(), 5}
  })
                  ->is_known_eq(*r));

  // Same values, widths declared instead of inferred: the binary form packs b
  // into 4 bits (get_signed_bits()), the n-ary form into whatever was asked for.
  EXPECT_EQ(Dlop::create_integer(2)->concat_op(*Dlop::create_integer(5))->to_just_i64(), (2 << 4) | 5);
  EXPECT_EQ(Dlop::concat_op(Dlop::create_integer(2), 2, Dlop::create_integer(5), 3)->to_just_i64(), (2 << 3) | 5);
}

TEST_F(Dlop_test, concat_op_nary_lane_masking) {
  // A negative lane becomes its two's-complement window, as in Verilog.
  EXPECT_EQ(Dlop::concat_op(Dlop::create_integer(-2), 3, Dlop::create_integer(0), 2)->to_just_i64(), 0b110'00);
  EXPECT_EQ(Dlop::concat_op(Dlop::create_integer(-1), 1, Dlop::create_integer(-1), 1)->to_just_i64(), 0b11);

  // A zero-width lane contributes nothing.
  EXPECT_EQ(Dlop::concat_op(Dlop::create_integer(3), 2, Dlop::create_integer(7), 0, Dlop::create_integer(1), 1)->to_just_i64(),
            0b11'1);

  // Any number of lanes; 1-bit lanes are the packed-bit-ring shape.
  auto bits = Dlop::concat_op(Dlop::create_integer(1),
                              1,
                              Dlop::create_integer(0),
                              1,
                              Dlop::create_integer(1),
                              1,
                              Dlop::create_integer(1),
                              1,
                              Dlop::create_integer(0),
                              1);
  EXPECT_EQ(bits->to_just_i64(), 0b10110);
}

TEST_F(Dlop_test, concat_op_nary_multiword) {
  // A lane crossing the word boundary, and one landing exactly on it.
  auto hi = Dlop::from_pyrope("0x1_0000_0000_0000_0000");  // bit 64
  auto r  = Dlop::concat_op(Dlop::create_integer(3), 2, hi, 65);
  EXPECT_TRUE(r->bit_test(64) && r->bit_test(65) && r->bit_test(66));
  EXPECT_FALSE(r->bit_test(63));
  EXPECT_EQ(r->get_last_bit_set(), 66);

  auto w = Dlop::concat_op(Dlop::create_integer(-1), 64, Dlop::create_integer(0), 64);
  EXPECT_TRUE(w->is_known_eq(*Dlop::from_pyrope("0xffffffffffffffff0000000000000000")));
  EXPECT_FALSE(w->is_negative());  // the headroom word keeps it unsigned
}

TEST_F(Dlop_test, concat_op_nary_unknowns_stay_in_lane) {
  // Unlike the Set_mask chain this replaces, an x-bit lands positionally: in
  // its own lane's window and nowhere else.
  auto unk = Dlop::from_pyrope("0sb0?1");  // 3 bits: 0, ?, 1
  auto r   = Dlop::concat_op(unk, 3, Dlop::create_integer(0), 5);
  EXPECT_TRUE(r->bit_test(5));   // the literal's '1' -> bit 5
  EXPECT_FALSE(r->bit_test(7));  // the literal's '0' -> bit 7
  EXPECT_FALSE(r->bit_test(4));  // the all-zero lane below

  int unknown_count = 0;
  for (int i = 0; i < 9; ++i) {
    auto bit = r->get_mask_op_opt(i, i + 1);
    if (bit->has_unknowns()) {
      ++unknown_count;
      EXPECT_EQ(i, 6) << "unknown bit escaped its lane";
    }
  }
  EXPECT_EQ(unknown_count, 1);
}

// A lane window wider than the value's stored words sign-extends BOTH planes:
// a value whose top stored bit is unknown stays unknown all the way up. (The
// extra plane used to fill with 0, turning those positions into known 1s — an
// unsound claim — and get_signed_bits()'s conservative unknown bound also tripped the
// fit assert on a legal `0sb?` lane.)
TEST_F(Dlop_test, concat_op_nary_unknown_sign_extends) {
  auto unk = Dlop::from_pyrope("0sb?");  // one unknown bit; the sign is unknown

  // Narrow lane: the whole window is unknown (must not assert).
  auto n = Dlop::concat_op(unk, 3, Dlop::create_integer(0), 2);
  for (int i = 2; i < 5; ++i) {
    EXPECT_TRUE(n->get_mask_op_opt(i, i + 1)->has_unknowns()) << "bit " << i;
  }

  // Lane wider than the stored word: the positions past it are unknown too.
  auto w = Dlop::concat_op(unk, 70, Dlop::create_integer(0), 2);
  for (int i : {2, 63, 64, 65, 66, 71}) {
    EXPECT_TRUE(w->get_mask_op_opt(i, i + 1)->has_unknowns()) << "bit " << i << " escaped the unknown sign extension";
  }
  // ... and the lane below it stays known-zero.
  EXPECT_FALSE(w->bit_test(0));
  EXPECT_FALSE(w->bit_test(1));
}

TEST_F(Dlop_test, concat_op_nary_non_numeric_is_nil) {
  auto s = Dlop::from_string("ab");
  EXPECT_TRUE(Dlop::concat_op(s, 8, Dlop::create_integer(1), 1)->is_nil());
  EXPECT_TRUE(Dlop::concat_op(Dlop::create_integer(1), 1, Dlop::nil(), 1)->is_nil());
  EXPECT_TRUE(Dlop::concat_op(Dlop::invalid(), 4, Dlop::create_integer(1), 1)->is_nil());
  // A negative width has no window either.
  EXPECT_TRUE(Dlop::concat_op(Dlop::create_integer(1), -1, Dlop::create_integer(1), 1)->is_nil());
}

TEST_F(Dlop_test, from_pyrope_nil) {
  // Bare nil/null tokens are the Pyrope nil literal — case-insensitive.
  for (auto* txt : {"nil", "Nil", "NIL", "NiL", "null", "Null", "NULL", "nUlL"}) {
    auto n = Dlop::from_pyrope(txt);
    EXPECT_TRUE(n->is_nil()) << "from_pyrope(\"" << txt << "\") should be nil";
    EXPECT_FALSE(n->is_string()) << "from_pyrope(\"" << txt << "\") should not be string";
  }

  // Quoted form keeps the original token as a string.
  auto q = Dlop::from_pyrope("'nil'");
  EXPECT_FALSE(q->is_nil());
  EXPECT_TRUE(q->is_string());
  EXPECT_EQ(q->to_string(), "nil");
}

TEST_F(Dlop_test, from_pyrope_bool_case_insensitive) {
  for (auto* txt : {"true", "True", "TRUE", "tRuE"}) {
    auto t = Dlop::from_pyrope(txt);
    EXPECT_TRUE(t->is_known_true()) << "from_pyrope(\"" << txt << "\") should be true";
  }
  for (auto* txt : {"false", "False", "FALSE", "fAlSe"}) {
    auto f = Dlop::from_pyrope(txt);
    EXPECT_TRUE(f->is_known_false()) << "from_pyrope(\"" << txt << "\") should be false";
  }
}

// =========================================================================
// Arithmetic tests
// =========================================================================
TEST_F(Dlop_test, add_op) {
  auto a = Dlop::from_pyrope("100");
  auto b = Dlop::from_pyrope("200");
  auto c = a->add_op(b);
  EXPECT_EQ(c->to_just_i64(), 300);
}

TEST_F(Dlop_test, add_op_negative) {
  auto a = Dlop::from_pyrope("10");
  auto b = Dlop::from_pyrope("-20");
  auto c = a->add_op(b);
  EXPECT_EQ(c->to_just_i64(), -10);
}

TEST_F(Dlop_test, sub_op) {
  auto a = Dlop::from_pyrope("100");
  auto b = Dlop::from_pyrope("30");
  auto c = a->sub_op(b);
  EXPECT_EQ(c->to_just_i64(), 70);
}

TEST_F(Dlop_test, mult_op) {
  auto a = Dlop::from_pyrope("7");
  auto b = Dlop::from_pyrope("6");
  auto c = a->mult_op(b);
  EXPECT_EQ(c->to_just_i64(), 42);
}

TEST_F(Dlop_test, mult_op_negative) {
  auto a = Dlop::from_pyrope("-3");
  auto b = Dlop::from_pyrope("4");
  auto c = a->mult_op(b);
  EXPECT_EQ(c->to_just_i64(), -12);
}

TEST_F(Dlop_test, div_op) {
  auto a = Dlop::from_pyrope("42");
  auto b = Dlop::from_pyrope("6");
  auto c = a->div_op(b);
  EXPECT_EQ(c->to_just_i64(), 7);
}

TEST_F(Dlop_test, neg_op) {
  auto a = Dlop::from_pyrope("42");
  auto b = a->neg_op();
  EXPECT_EQ(b->to_just_i64(), -42);
}

// =========================================================================
// Bitwise tests
// =========================================================================
TEST_F(Dlop_test, or_op) {
  auto a = Dlop::from_pyrope("0ub1010");
  auto b = Dlop::from_pyrope("0ub0101");
  auto c = a->or_op(b);
  EXPECT_EQ(c->to_just_i64(), 0xF);
}

TEST_F(Dlop_test, and_op) {
  auto a = Dlop::from_pyrope("0ub1110");
  auto b = Dlop::from_pyrope("0ub1011");
  auto c = a->and_op(b);
  EXPECT_EQ(c->to_just_i64(), 0b1010);
}

TEST_F(Dlop_test, xor_op) {
  auto a = Dlop::from_pyrope("0ub1100");
  auto b = Dlop::from_pyrope("0ub1010");
  auto c = a->xor_op(b);
  EXPECT_EQ(c->to_just_i64(), 0b0110);
}

TEST_F(Dlop_test, not_op) {
  auto a = Dlop::create_integer(0);
  auto b = a->not_op();
  EXPECT_EQ(b->to_just_i64(), -1);

  auto c = Dlop::create_integer(5);
  auto d = c->not_op();
  EXPECT_EQ(d->to_just_i64(), -6);
}

// Nil propagates through bitwise/logical ops, with the boolean short-circuit
// identities (false AND _, true OR _) still folding to a concrete result.
TEST_F(Dlop_test, and_or_xor_not_propagate_nil) {
  auto t = Dlop::create_bool(true);
  auto f = Dlop::create_bool(false);
  auto n = Dlop::nil();

  // and_op: false short-circuits, everything else with a nil → nil
  EXPECT_TRUE(n->and_op(*n)->is_nil());
  EXPECT_TRUE(n->and_op(*t)->is_nil());
  EXPECT_TRUE(t->and_op(*n)->is_nil());
  EXPECT_TRUE(n->and_op(*f)->is_known_false());
  EXPECT_TRUE(f->and_op(*n)->is_known_false());

  // or_op: true short-circuits, everything else with a nil → nil
  EXPECT_TRUE(n->or_op(*n)->is_nil());
  EXPECT_TRUE(n->or_op(*f)->is_nil());
  EXPECT_TRUE(f->or_op(*n)->is_nil());
  EXPECT_TRUE(n->or_op(*t)->is_known_true());
  EXPECT_TRUE(t->or_op(*n)->is_known_true());

  // xor_op: no short-circuit identity → any nil operand poisons the result
  EXPECT_TRUE(n->xor_op(*n)->is_nil());
  EXPECT_TRUE(n->xor_op(*t)->is_nil());
  EXPECT_TRUE(t->xor_op(*n)->is_nil());

  // not_op: unset stays unset
  EXPECT_TRUE(n->not_op()->is_nil());
}

// Illegal operands must never crash/assert — they yield nil. Mirrors the
// dlop_robust_check sweep, pinning the representative cases per op. (The
// no-arg get_mask_op / reductions / mux keep their established invalid
// sentinels and are intentionally not asserted here.)
TEST_F(Dlop_test, illegal_operands_return_nil) {
  auto i   = Dlop::create_integer(42);
  auto s   = Dlop::create_string("hi");
  auto n   = Dlop::nil();
  auto inv = Dlop::invalid();
  auto ref = Dlop::from_ref("r");
  auto z   = Dlop::create_integer(0);
  auto neg = Dlop::create_integer(-1);
  auto big = Dlop::from_pyrope("0x123456789ABCDEF0123456789ABCDEF0");

  // Arithmetic with a non-numeric operand (string / nil / invalid / ref) → nil.
  for (auto* bad : {&s, &n, &inv, &ref}) {
    EXPECT_TRUE(i->add_op(**bad)->is_nil());
    EXPECT_TRUE((*bad)->add_op(*i)->is_nil());
    EXPECT_TRUE(i->sub_op(**bad)->is_nil());
    EXPECT_TRUE(i->mult_op(**bad)->is_nil());
    EXPECT_TRUE(i->div_op(**bad)->is_nil());
    EXPECT_TRUE(i->rem_op(**bad)->is_nil());
    EXPECT_TRUE((*bad)->neg_op()->is_nil());
  }
  // Bitwise with a string / invalid / ref operand → nil. (A `nil` operand keeps
  // the documented boolean short-circuit identities — see the test above.)
  for (auto* bad : {&s, &inv, &ref}) {
    EXPECT_TRUE(i->or_op(**bad)->is_nil());
    EXPECT_TRUE(i->and_op(**bad)->is_nil());
    EXPECT_TRUE(i->xor_op(**bad)->is_nil());
    EXPECT_TRUE((*bad)->not_op()->is_nil());
  }

  // Division / remainder by zero → X: every bit unknown (Verilog all-x), not nil.
  for (const auto& q : {i->div_op(*z), i->rem_op(*z), big->div_op(*z)}) {
    EXPECT_FALSE(q->is_nil());
    EXPECT_TRUE(q->has_unknowns());
    EXPECT_TRUE(q->same_repr(*Dlop::unknown()));
  }
  // A fully unknown value prints every bit unknown, the sign bit too.
  EXPECT_EQ(Dlop::unknown()->to_binary().find_first_not_of('?'), std::string::npos) << Dlop::unknown()->to_binary();
  // A divisor that may be zero (0ub?0) may give X; one with a known 1 may not.
  EXPECT_TRUE(i->div_op(*Dlop::from_pyrope("0ub?0"))->same_repr(*Dlop::unknown()));
  EXPECT_FALSE(i->div_op(*Dlop::from_pyrope("0ub?1"))->same_repr(*Dlop::unknown()));

  // Shifts: negative, non-integer, and astronomically large amounts → nil.
  EXPECT_TRUE(i->shl_op(*neg)->is_nil());
  EXPECT_TRUE(i->shl_op(*s)->is_nil());
  EXPECT_TRUE(i->shl_op(*ref)->is_nil());
  EXPECT_TRUE(i->shl_op(*big)->is_nil());  // would need ~10^37 words
  EXPECT_TRUE(i->sra_op(*neg)->is_nil());
  EXPECT_TRUE(i->sra_op(*s)->is_nil());

  // A small, valid shift still works.
  EXPECT_EQ(i->shl_op(*Dlop::create_integer(4))->to_just_i64(), 42 << 4);

  // sext: non-numeric base / bad bit count → nil; in-range still works.
  EXPECT_TRUE(s->sext_op(*Dlop::create_integer(3))->is_nil());
  EXPECT_TRUE(i->sext_op(*neg)->is_nil());
  EXPECT_TRUE(i->sext_op(*s)->is_nil());
  EXPECT_TRUE(i->sext_op(*Dlop::create_integer(5))->is_negative());  // bit5 of 42 set

  // Range operations reject non-numeric operands and oversized results.
  EXPECT_TRUE(i->set_mask_op_opt(0, INT32_MAX, *i)->is_nil());
  EXPECT_TRUE(s->set_mask_op_opt(0, 8, *i)->is_nil());

  // Two definitely-active controls break the cell's one-hot-or-zero obligation
  // → nil. A non-numeric control is illegal → nil.
  auto on  = Dlop::create_integer(1);
  auto v10 = Dlop::create_integer(10);
  auto v20 = Dlop::create_integer(20);
  EXPECT_TRUE(Dlop::hotmux_op({on, v10, on, v20})->is_nil());
  EXPECT_TRUE(Dlop::hotmux_op({s, v10})->is_nil());

  // concat with nil / invalid → nil.
  EXPECT_TRUE(i->concat_op(*n)->is_nil());
  EXPECT_TRUE(n->concat_op(*i)->is_nil());
}

// =========================================================================
// Shift tests
// =========================================================================
TEST_F(Dlop_test, shl_op) {
  auto a = Dlop::from_pyrope("1");
  auto b = a->shl_op(Dlop::create_integer(4));
  EXPECT_EQ(b->to_just_i64(), 16);
}

TEST_F(Dlop_test, sra_op) {
  auto a = Dlop::from_pyrope("0xff");
  auto b = a->sra_op(Dlop::create_integer(4));
  EXPECT_EQ(b->to_just_i64(), 0xf);
}

// =========================================================================
// Comparison tests
// =========================================================================
TEST_F(Dlop_test, comparisons) {
  auto a = Dlop::from_pyrope("10");
  auto b = Dlop::from_pyrope("20");

  EXPECT_TRUE(a->lt_op(b)->is_known_true());
  EXPECT_TRUE(a->le_op(b)->is_known_true());
  EXPECT_TRUE(a->gt_op(b)->is_known_false());
  EXPECT_TRUE(a->ge_op(b)->is_known_false());
  EXPECT_FALSE(a->is_known_eq(*b));
  EXPECT_FALSE(a->same_repr(*b));
}

TEST_F(Dlop_test, eq_op) {
  auto a = Dlop::from_pyrope("42");
  auto b = Dlop::from_pyrope("42");
  auto c = a->eq_op(b);
  EXPECT_TRUE(c->is_known_true());

  auto d = Dlop::from_pyrope("43");
  auto e = a->eq_op(d);
  EXPECT_TRUE(e->is_known_false());
}

// =========================================================================
// Query tests
// =========================================================================
TEST_F(Dlop_test, get_signed_bits) {
  EXPECT_EQ(Dlop::create_integer(0)->get_signed_bits(), 0);
  EXPECT_EQ(Dlop::create_integer(1)->get_signed_bits(), 2);
  EXPECT_EQ(Dlop::create_integer(-1)->get_signed_bits(), 1);
  EXPECT_EQ(Dlop::create_integer(7)->get_signed_bits(), 4);
  EXPECT_EQ(Dlop::create_integer(-8)->get_signed_bits(), 4);
}

TEST_F(Dlop_test, is_mask) {
  EXPECT_TRUE(Dlop::from_pyrope("0xF")->is_mask());
  EXPECT_TRUE(Dlop::from_pyrope("0xFF")->is_mask());
  EXPECT_TRUE(Dlop::from_pyrope("1")->is_mask());
  EXPECT_FALSE(Dlop::from_pyrope("0")->is_mask());
  EXPECT_FALSE(Dlop::from_pyrope("6")->is_mask());
}

TEST_F(Dlop_test, is_power2) {
  EXPECT_TRUE(Dlop::from_pyrope("1")->is_power2());
  EXPECT_TRUE(Dlop::from_pyrope("0x100")->is_power2());
  EXPECT_FALSE(Dlop::from_pyrope("3")->is_power2());
  EXPECT_FALSE(Dlop::from_pyrope("0")->is_power2());
}

TEST_F(Dlop_test, popcount_test) {
  EXPECT_EQ(Dlop::from_pyrope("0ub1010")->popcount(), 2);
  EXPECT_EQ(Dlop::from_pyrope("0xFF")->popcount(), 8);
}

TEST_F(Dlop_test, popcount_op_known) {
  // No unknowns → exact count, fully known.
  auto a = Dlop::from_pyrope("0ub1010")->popcount_op();
  EXPECT_FALSE(a->has_unknowns());
  EXPECT_EQ(a->to_just_i64(), 2);

  auto b = Dlop::from_pyrope("0xFF")->popcount_op();
  EXPECT_FALSE(b->has_unknowns());
  EXPECT_EQ(b->to_just_i64(), 8);

  auto z = Dlop::from_pyrope("0")->popcount_op();
  EXPECT_FALSE(z->has_unknowns());
  EXPECT_EQ(z->to_just_i64(), 0);
}

TEST_F(Dlop_test, popcount_op_unknown_range) {
  // 0sb011?000: two known-set bits + one unknown → popcount in {2,3} = 0ub1?.
  auto a = Dlop::from_pyrope("0sb011?000")->popcount_op();
  EXPECT_TRUE(a->has_unknowns());
  EXPECT_TRUE(a->same_repr(*Dlop::from_pyrope("0ub1?")));

  // 0sb00111??00: three known-set bits + two unknown → {3,4,5}. The tightest
  // ternary cube covering [3,5] is 0ub??? (the bits diverge from bit 2 down).
  auto b = Dlop::from_pyrope("0sb00111??00")->popcount_op();
  EXPECT_TRUE(b->has_unknowns());
  EXPECT_TRUE(b->same_repr(*Dlop::from_pyrope("0ub???")));

  // Four unknown bits, non-negative → popcount in [0,4] → tightest cube 0ub???
  // (covers [0,7], the minimal prefix cube containing [0,4]). Uses an unsigned
  // literal so the leading '?' is not a sign bit that would extend unbounded.
  auto c = Dlop::from_pyrope("0ub????")->popcount_op();
  EXPECT_TRUE(c->has_unknowns());
  EXPECT_TRUE(c->same_repr(*Dlop::from_pyrope("0ub???")));

  // Single unknown bit, no known-set bits → {0,1} = 0ub? (explicit 0 sign bit).
  auto d = Dlop::from_pyrope("0sb0?")->popcount_op();
  EXPECT_TRUE(d->has_unknowns());
  EXPECT_TRUE(d->same_repr(*Dlop::from_pyrope("0ub?")));
}

TEST_F(Dlop_test, popcount_op_negative) {
  // A negative value has an unbounded set-bit count (infinite sign extension),
  // so popcount_op leaves every bit unknown until a counting width is supplied.
  EXPECT_TRUE(Dlop::from_pyrope("-1")->is_negative());
  EXPECT_TRUE(Dlop::from_pyrope("-1")->popcount_op()->same_repr(*Dlop::unknown()));
  EXPECT_TRUE(Dlop::from_pyrope("-5")->popcount_op()->same_repr(*Dlop::unknown()));
}

TEST_F(Dlop_test, popcount_op_negative_or_unknown_sign) {
  // Popcount is unbounded for negative values and for an unknown sign bit;
  // both leave every bit unknown.
  auto neg = Dlop::from_pyrope("0sb1010")->popcount_op();  // signed, negative
  EXPECT_TRUE(neg->has_unknowns());
  EXPECT_TRUE(neg->same_repr(*Dlop::unknown()));

  auto usign = Dlop::from_pyrope("0sb????")->popcount_op();  // unknown sign bit
  EXPECT_TRUE(usign->has_unknowns());
  EXPECT_TRUE(usign->same_repr(*Dlop::unknown()));

  auto usign2 = Dlop::from_pyrope("0sb?010")->popcount_op();  // 0sb?...
  EXPECT_TRUE(usign2->same_repr(*Dlop::unknown()));
}

TEST_F(Dlop_test, to_pyrope_roundtrip) {
  auto check = [](std::string_view txt) {
    auto d = Dlop::from_pyrope(txt);
    auto l = Lconst::from_pyrope(txt);
    EXPECT_EQ(d->to_pyrope(), l.to_pyrope()) << "mismatch for input: " << txt;
  };

  check("0");
  check("1");
  check("-1");
  check("42");
  check("-42");
  check("0xff");
  check("-0xff");
  check("0ub1010");
  // "true"/"false" differ: Dlop has Boolean type returning "true"/"false",
  // Lconst stores as numeric -1/0 returning "-1"/"0"
}

TEST_F(Dlop_test, to_decimal_string) {
  EXPECT_EQ(Dlop::create_integer(0)->to_decimal_string(), "0");
  EXPECT_EQ(Dlop::create_integer(5)->to_decimal_string(), "5");
  EXPECT_EQ(Dlop::create_integer(100)->to_decimal_string(), "100");  // decimal, not 0x64
  EXPECT_EQ(Dlop::create_integer(-100)->to_decimal_string(), "-100");
  EXPECT_EQ(Dlop::create_integer(1234567890123LL)->to_decimal_string(), "1234567890123");
  // Wider than 64 bits: 2^100 = 1267650600228229401496703205376 (to_just_i64 would overflow).
  auto big = Dlop::create_integer(1)->shl_op(*Dlop::create_integer(100));
  EXPECT_EQ(big->to_decimal_string(), "1267650600228229401496703205376");
}

TEST_F(Dlop_test, to_hex_string) {
  EXPECT_EQ(Dlop::create_integer(0)->to_hex_string(), "0x0");
  EXPECT_EQ(Dlop::create_integer(255)->to_hex_string(), "0xff");
  EXPECT_EQ(Dlop::create_integer(-255)->to_hex_string(), "-0xff");
  // 2^64 (needs >1 word): hex round-trips with no int64 overflow.
  auto big = Dlop::create_integer(1)->shl_op(*Dlop::create_integer(64));
  EXPECT_EQ(big->to_hex_string(), "0x10000000000000000");
}

// =========================================================================
// Unknown propagation tests
// =========================================================================
TEST_F(Dlop_test, unknown_basic) {
  auto a = Dlop::from_pyrope("0ub1?0");
  EXPECT_TRUE(a->has_unknowns());

  auto bin = a->to_binary();
  EXPECT_GE(bin.size(), 3u);  // at least 3 bits
}

TEST_F(Dlop_test, and_unknown) {
  // 0 AND ? = 0 (known)
  // 1 AND ? = ? (unknown)
  auto a = Dlop::from_pyrope("0ub10");
  auto b = Dlop::from_pyrope("0ub??");
  auto c = a->and_op(b);
  // bit 0: 0 AND ? = 0 (known 0)
  // bit 1: 1 AND ? = ? (unknown)
  EXPECT_TRUE(c->has_unknowns());
}

TEST_F(Dlop_test, or_unknown) {
  // 1 OR ? = 1 (known)
  // 0 OR ? = ? (unknown)
  auto a = Dlop::from_pyrope("0ub10");
  auto b = Dlop::from_pyrope("0ub??");
  auto c = a->or_op(b);
  // bit 0: 0 OR ? = ? (unknown)
  // bit 1: 1 OR ? = 1 (known 1)
  EXPECT_TRUE(c->has_unknowns());
}

// =========================================================================
// Nil — tagged-unit
// =========================================================================
TEST_F(Dlop_test, is_known_zero_basic) {
  // Integer zero is is_known_zero; nonzero, nil, invalid, string are not.
  EXPECT_TRUE(Dlop::create_integer(0)->is_known_zero());
  EXPECT_FALSE(Dlop::create_integer(1)->is_known_zero());
  EXPECT_FALSE(Dlop::create_integer(-1)->is_known_zero());

  EXPECT_FALSE(Dlop::nil()->is_known_zero());
  EXPECT_FALSE(Dlop::invalid()->is_known_zero());
  EXPECT_FALSE(Dlop::create_string("")->is_known_zero());
  EXPECT_FALSE(Dlop::from_pyrope("0sb??")->is_known_zero());  // unknown bits
  // Boolean false also reads as is_known_zero (numeric-context zero).
  EXPECT_TRUE(Dlop::create_bool(false)->is_known_zero());
  EXPECT_FALSE(Dlop::create_bool(true)->is_known_zero());
}

TEST_F(Dlop_test, nil_is_distinct) {
  auto n = Dlop::nil();
  EXPECT_TRUE(n->is_nil());
  EXPECT_FALSE(n->is_invalid());
  EXPECT_FALSE(n->is_integer());
  auto inv = Dlop::invalid();
  EXPECT_FALSE(inv->is_nil());
  EXPECT_TRUE(inv->is_invalid());
}

// =========================================================================
// Mask helpers
// =========================================================================
TEST_F(Dlop_test, get_mask_value_static) {
  EXPECT_EQ(Dlop::get_mask_value(0)->to_just_i64(), 0);  // 2^0 - 1
  EXPECT_EQ(Dlop::get_mask_value(1)->to_just_i64(), 1);
  EXPECT_EQ(Dlop::get_mask_value(4)->to_just_i64(), 0xF);
  EXPECT_EQ(Dlop::get_mask_value(8)->to_just_i64(), 0xFF);
  EXPECT_EQ(Dlop::get_mask_value(16)->to_just_i64(), 0xFFFF);

  // 63/64/65: the word-boundary masks. 2^64-1 is the 2-word value {-1, 0}
  // whose Blop::get_signed_bitsn top==0 fallthrough used to misread the low word
  // as the int64 -1 (bits=1, to_pyrope "-1").
  EXPECT_EQ(Dlop::get_mask_value(63)->get_signed_bits(), 64);
  EXPECT_EQ(Dlop::get_mask_value(64)->get_signed_bits(), 65);
  EXPECT_FALSE(Dlop::get_mask_value(64)->is_negative());
  EXPECT_FALSE(Dlop::get_mask_value(64)->is_just_i64());
  EXPECT_EQ(std::string(Dlop::get_mask_value(64)->to_pyrope()), "0x0ffffffffffffffff");
  EXPECT_EQ(Dlop::get_mask_value(65)->get_signed_bits(), 66);
}

TEST_F(Dlop_test, get_mask_value_range) {
  // bits [3..0] -> 0xF
  EXPECT_EQ(Dlop::get_mask_value(3, 0)->to_just_i64(), 0xF);
  // bits [7..4] -> 0xF0
  EXPECT_EQ(Dlop::get_mask_value(7, 4)->to_just_i64(), 0xF0);
  // single bit h==l
  EXPECT_EQ(Dlop::get_mask_value(5, 5)->to_just_i64(), 0x20);
}

TEST_F(Dlop_test, get_neg_mask_value_static) {
  // -1 << 4 == -16
  EXPECT_EQ(Dlop::get_neg_mask_value(4)->to_just_i64(), -16);
  // -2^bits for every bits >= 0 (these two used to return +1)
  EXPECT_EQ(Dlop::get_neg_mask_value(0)->to_just_i64(), -1);
  EXPECT_EQ(Dlop::get_neg_mask_value(1)->to_just_i64(), -2);
  EXPECT_EQ(Dlop::get_neg_mask_value(2)->to_just_i64(), -4);
  EXPECT_EQ(Dlop::get_neg_mask_value(8)->to_just_i64(), -256);
}

TEST_F(Dlop_test, get_mask_range_continuous) {
  // 0ub0000_1111 -> (0, range_end)
  auto a = Dlop::create_integer(0xF);
  auto r = a->get_mask_range();
  EXPECT_EQ(r.first, 0);
  EXPECT_GE(r.second, 3);
}

TEST_F(Dlop_test, get_mask_range_shifted) {
  // 0ub1111_0000 -> trailing 4 zeros + mask
  auto a = Dlop::create_integer(0xF0);
  auto r = a->get_mask_range();
  EXPECT_EQ(r.first, 4);
}

TEST_F(Dlop_test, mask_range_forms) {
  // get_mask_op_opt(lo, hi) == get_mask_op(get_mask_value(hi-1, lo))
  auto v = Dlop::from_pyrope("0x0f0");
  EXPECT_EQ(v->get_mask_op_opt(4, 8)->to_just_i64(), 0xf);
  EXPECT_EQ(v->get_mask_op_opt(0, 4)->to_just_i64(), 0);
  EXPECT_EQ(v->get_mask_op_opt(7, 8)->to_just_i64(), 1);  // unsigned single bit: never -1
  EXPECT_EQ(v->get_mask_op_opt(3, 4)->to_just_i64(), 0);
  EXPECT_EQ(v->get_mask_op_opt(4, 5)->to_just_i64(), 1);
  EXPECT_EQ(v->get_mask_op_opt(3, 3)->to_just_i64(), 0);  // empty range
  EXPECT_EQ(v->get_mask_op_opt(4, 8)->to_just_i64(), Lconst(0xf0).get_mask_op(Lconst(0xf0)).to_i());

  // set_mask_op_opt(lo, hi, value) == set_mask_op(get_mask_value(hi-1, lo), value)
  auto base = Dlop::create_integer(0xff);
  EXPECT_EQ(base->set_mask_op_opt(4, 8, *Dlop::create_integer(0xa))->to_just_i64(), 0xaf);
  EXPECT_EQ(base->set_mask_op_opt(0, 0, *Dlop::create_integer(0xa))->to_just_i64(), 0xff);  // empty range
  EXPECT_EQ(base->set_mask_op_opt(4, 8, *Dlop::create_integer(0xa))->to_just_i64(),
            Lconst(0xff).set_mask_op(Lconst(0xf0), Lconst(0xa)).to_i());
}

TEST_F(Dlop_test, get_mask_op_multibit_packed) {
  auto v = Dlop::create_integer(0xfeed);
  // mask 0xff selects the low byte → 0xed
  EXPECT_EQ(v->get_mask_op_opt(0, 8)->to_just_i64(), 0xed);
  // contiguous mask 0xf00 selects nibble [11..8] → 0xe (packed low)
  EXPECT_EQ(v->get_mask_op_opt(8, 12)->to_just_i64(), 0xe);
}

// get_mask_op(mask) — a NEGATIVE source is sign-extended past its minimal
// width before extraction (the result is unsigned). Regression: -1 has a
// minimal width of one sign bit, so capping extraction at src_bits wrongly
// returned 1 instead of 0xff for get_mask(-1, 0xff).
TEST_F(Dlop_test, get_mask_op_negative_source_sign_extends) {
  auto neg1 = Dlop::create_integer(-1);
  EXPECT_EQ(neg1->get_mask_op_opt(0, 8)->to_just_i64(), 0xff);  // low 8 bits of ...1111
  EXPECT_EQ(neg1->get_mask_op_opt(0, 4)->to_just_i64(), 0xf);   // low 4 bits
  EXPECT_EQ(neg1->get_mask_op_opt(0, 16)->to_just_i64(), 0xffff);

  // -2 == ...11111110 → low byte is 0xfe.
  auto neg2 = Dlop::create_integer(-2);
  EXPECT_EQ(neg2->get_mask_op_opt(0, 8)->to_just_i64(), 0xfe);

  // Positive sources are unaffected (sign bit is 0 above their width).
  auto p511 = Dlop::create_integer(0x1ff);
  EXPECT_EQ(p511->get_mask_op_opt(0, 8)->to_just_i64(), 0xff);
}

// get_mask_op(mask) — the pack is UNSIGNED at every width, a single selected
// bit included: a set bit reads back as 1, never as the signed -1.
TEST_F(Dlop_test, get_mask_op_single_bit_set_is_one) {
  // 0ub1010, bit 1 mask → bit is set → 1
  auto v = Dlop::create_integer(0b1010);
  auto r = v->get_mask_op_opt(1, 2);
  EXPECT_EQ(r->to_just_i64(), 1);
  EXPECT_FALSE(r->is_negative());

  // Selecting the only bit of an all-ones source is still 1, not -1.
  EXPECT_EQ(Dlop::create_integer(0b100)->get_mask_op_opt(2, 3)->to_just_i64(), 1);
  EXPECT_EQ(Dlop::create_integer(-1)->get_mask_op_opt(0, 1)->to_just_i64(), 1);
  // An empty mask selects nothing.
  EXPECT_EQ(Dlop::create_integer(0b1010)->get_mask_op_opt(0, 0)->to_just_i64(), 0);
}

TEST_F(Dlop_test, get_mask_op_single_bit_clear_is_zero) {
  // 0ub1010, bit 0 mask → bit clear → 0
  auto v = Dlop::create_integer(0b1010);
  auto r = v->get_mask_op_opt(0, 1);
  EXPECT_EQ(r->to_just_i64(), 0);
  EXPECT_FALSE(r->is_negative());
}

// get_mask_op(mask) — when the selected bit is an unknown, the result is
// a 1-bit unknown (0sb?), not 0 or -1.
TEST_F(Dlop_test, get_mask_op_single_bit_unknown) {
  // 0sb10?0: bit 0 = 0, bit 1 = ?, bit 2 = 0, bit 3 = 1.
  auto v = Dlop::from_pyrope("0sb10?0");

  // Selecting bit 1 (the ?) → 1-bit unknown (structurally equal to unknown(1)).
  auto r_unk = v->get_mask_op_opt(1, 2);
  EXPECT_TRUE(r_unk->has_unknowns());
  EXPECT_EQ(r_unk->to_pyrope(), Dlop::unknown(1)->to_pyrope());

  // Selecting bit 3 (known 1) → 1.
  auto r_set = v->get_mask_op_opt(3, 4);
  EXPECT_FALSE(r_set->has_unknowns());
  EXPECT_EQ(r_set->to_just_i64(), 1);

  // Selecting bit 0 (known 0) → 0.
  auto r_clr = v->get_mask_op_opt(0, 1);
  EXPECT_FALSE(r_clr->has_unknowns());
  EXPECT_EQ(r_clr->to_just_i64(), 0);
}

// Unknown bits inside a multi-bit selection propagate to the packed result.
TEST_F(Dlop_test, get_mask_op_multibit_unknown_propagates) {
  // 0sb10?0, mask 0b1110 → bits 3,2,1 → 1,0,? → packed LSB-first: ?,0,1
  auto v = Dlop::from_pyrope("0sb10?0");
  auto r = v->get_mask_op_opt(1, 4);
  EXPECT_TRUE(r->has_unknowns());
  EXPECT_GE(r->get_signed_bits(), 3);
}

// =========================================================================
// Serialize / unserialize roundtrip
// =========================================================================
TEST_F(Dlop_test, serialize_roundtrip_int) {
  auto a = Dlop::create_integer(0x12345678);
  auto s = a->serialize();
  auto b = Dlop::unserialize(s);
  EXPECT_EQ(a->to_just_i64(), b->to_just_i64());
  EXPECT_EQ(a->type, b->type);
}

TEST_F(Dlop_test, serialize_roundtrip_negative) {
  auto a = Dlop::create_integer(-12345);
  auto s = a->serialize();
  auto b = Dlop::unserialize(s);
  EXPECT_EQ(a->to_just_i64(), b->to_just_i64());
}

TEST_F(Dlop_test, serialize_roundtrip_unknown) {
  auto a = Dlop::from_pyrope("0sb1?0?");
  auto s = a->serialize();
  auto b = Dlop::unserialize(s);
  EXPECT_EQ(a->to_pyrope(), b->to_pyrope());
}

TEST_F(Dlop_test, serialize_roundtrip_invalid_nil) {
  auto inv = Dlop::invalid();
  auto s   = inv->serialize();
  auto r   = Dlop::unserialize(s);
  EXPECT_TRUE(r->is_invalid());

  auto n  = Dlop::nil();
  auto s2 = n->serialize();
  auto r2 = Dlop::unserialize(s2);
  EXPECT_TRUE(r2->is_nil());
}

// =========================================================================
// Hash stability
// =========================================================================
TEST_F(Dlop_test, hash_consistency) {
  auto a = Dlop::create_integer(42);
  auto b = Dlop::create_integer(42);
  EXPECT_EQ(a->hash(), b->hash());
  auto c = Dlop::create_integer(43);
  EXPECT_NE(a->hash(), c->hash());
}

TEST_F(Dlop_test, hash_distinguishes_types) {
  auto i = Dlop::create_integer(0);
  auto b = Dlop::create_bool(false);
  // Different type tag -> different hash even when payload near-zero
  EXPECT_NE(i->hash(), b->hash());
}

// =========================================================================
// to_field
// =========================================================================
TEST_F(Dlop_test, to_field_integer) {
  EXPECT_EQ(Dlop::create_integer(0)->to_field(), "0");
  EXPECT_EQ(Dlop::create_integer(7)->to_field(), "7");
  EXPECT_EQ(Dlop::create_integer(42)->to_field(), "42");
}

TEST_F(Dlop_test, to_field_string) {
  auto s = Dlop::create_string("foo");
  EXPECT_EQ(s->to_field(), "foo");
}

// =========================================================================
// to_known_rand
// =========================================================================
TEST_F(Dlop_test, to_known_rand_no_unknowns_identity) {
  auto a = Dlop::create_integer(0xA5);
  auto b = a->to_known_rand();
  EXPECT_FALSE(b->has_unknowns());
  EXPECT_EQ(b->to_just_i64(), 0xA5);
}

TEST_F(Dlop_test, to_known_rand_strips_unknowns) {
  auto a = Dlop::from_pyrope("0sb1??1");
  EXPECT_TRUE(a->has_unknowns());
  auto b = a->to_known_rand();
  EXPECT_FALSE(b->has_unknowns());
}

// =========================================================================
// std::format integration
// =========================================================================
TEST_F(Dlop_test, format_integration_value) {
  auto a = Dlop::create_integer(42);
  EXPECT_EQ(std::format("{}", *a), "42");
}

TEST_F(Dlop_test, format_integration_spool_ptr) {
  auto a = Dlop::create_integer(7);
  EXPECT_EQ(std::format("{}", a), "7");
  spool_ptr<Dlop> empty;
  EXPECT_EQ(std::format("{}", empty), "");
}

// =========================================================================
// Three-valued op tests (TODO: hlop_todo.md)
// =========================================================================
TEST_F(Dlop_test, eq_known_bits_decide_false) {
  // bit 0: known 0 vs known 1 — disagree → result must be definite false.
  auto a = Dlop::from_pyrope("0sb?00");
  auto b = Dlop::from_pyrope("0sb?01");
  auto r = a->eq_op(*b);
  EXPECT_TRUE(r->is_known_false());
}

TEST_F(Dlop_test, eq_unknown_when_known_bits_agree) {
  // every known position agrees (bit 0=0, bit 2=1); only bit 1 unknown on both.
  auto a = Dlop::from_pyrope("0sb1?0");
  auto b = Dlop::from_pyrope("0sb1?0");
  auto r = a->eq_op(*b);
  EXPECT_FALSE(r->is_known_true());
  EXPECT_FALSE(r->is_known_false());
  EXPECT_TRUE(r->has_unknowns());
}

TEST_F(Dlop_test, eq_known_bits_decide_false_top) {
  // bit 0: known 0 vs known 1 — decides false (bit 1 unknown on LHS).
  auto a = Dlop::from_pyrope("0sb1?0");
  auto b = Dlop::from_pyrope("0sb111");
  auto r = a->eq_op(*b);
  EXPECT_TRUE(r->is_known_false());
}

TEST_F(Dlop_test, lt_decided_by_top_sign_bit) {
  // 0sb01 (+1) < 0sb1? (negative): top bit known-different — definite.
  auto a = Dlop::from_pyrope("0sb01");
  auto b = Dlop::from_pyrope("0sb1?");
  // a > b numerically (a positive, b negative).
  EXPECT_TRUE(a->gt_op(*b)->is_known_true());
  EXPECT_TRUE(b->lt_op(*a)->is_known_true());
}

TEST_F(Dlop_test, lt_unknown_when_decided_bit_unknown) {
  // 0sb1?0 vs 0sb111: top bit agrees, bit 1 unknown on LHS → unknown.
  auto a = Dlop::from_pyrope("0sb1?0");
  auto b = Dlop::from_pyrope("0sb111");
  auto r = a->lt_op(*b);
  EXPECT_TRUE(r->has_unknowns());
  EXPECT_FALSE(r->is_known_true());
  EXPECT_FALSE(r->is_known_false());
}

TEST_F(Dlop_test, ge_equal_known_bits_only_unknown) {
  // 0sb1?0 vs 0sb1?0: known bits all match, bit 1 unknown on both sides. The
  // conservative MSB walk gives up at the first unknown bit → unknown.
  auto a = Dlop::from_pyrope("0sb1?0");
  auto b = Dlop::from_pyrope("0sb1?0");
  auto r = a->ge_op(*b);
  EXPECT_TRUE(r->has_unknowns());
}

TEST_F(Dlop_test, add_unknown_grows_carry) {
  // 0sb?? + 1: every bit unknown — carry expansion keeps the result fully
  // unknown (base=-1, extra=-1 in one word). Width-sensitive consumers see
  // a >=2-bit unknown.
  auto a = Dlop::from_pyrope("0sb??");
  auto r = a->add_op(Dlop::create_integer(1));
  EXPECT_TRUE(r->has_unknowns());
  EXPECT_GE(r->get_signed_bits(), 2);
}

TEST_F(Dlop_test, add_unknown_does_not_propagate_past_known_zero) {
  // 0sb1?00 + 1: carry from bit 0 (1) hits known 0 at bit 1 → carry dies.
  // Bit 2 stays unknown, bit 3 stays known 1. So result bit 0 is 1, bit 1 is
  // 0, bit 2 unknown, bit 3 known 1.
  // (Current implementation widens "unknown above lowest unknown" which is a
  // conservative envelope; bit 3 may also be flagged unknown by the
  // hi_fill path. We assert the bits that the spec considers must-known and
  // accept the conservative envelope above the unknown.)
  auto a = Dlop::from_pyrope("0sb1?00");
  auto r = a->add_op(Dlop::create_integer(1));
  // Bit 0 of the result must be a definite 1 (no unknowns flow from below).
  EXPECT_NE(r->base()[0] & 1, 0);
  EXPECT_EQ(r->extra()[0] & 1, 0);
}

TEST_F(Dlop_test, ror_unknown_unary) {
  // ror on a value whose only set bits are unknown → 1-bit unknown.
  auto u = Dlop::from_pyrope("0sb?0");
  auto r = u->ror_op();
  EXPECT_TRUE(r->has_unknowns());
}

TEST_F(Dlop_test, ror_known_true_with_unknowns) {
  // Any known-set bit forces the OR-reduction to true regardless of unknowns.
  auto v = Dlop::from_pyrope("0sb?1");  // bit 0 known 1, bit 1 unknown
  auto r = v->ror_op();
  EXPECT_TRUE(r->is_known_true());
}

TEST_F(Dlop_test, and_with_zero_is_zero) {
  // Identity fold: v & 0 == 0, even when v has unknowns.
  auto v = Dlop::from_pyrope("0sb?1?0");
  auto z = Dlop::create_integer(0);
  auto r = v->and_op(*z);
  EXPECT_TRUE(r->is_known_zero());
  EXPECT_FALSE(r->has_unknowns());
}

TEST_F(Dlop_test, and_unknown_truth_table_across_bits) {
  auto a = Dlop::from_pyrope("0ub111_000_???");
  auto b = Dlop::from_pyrope("0ub01?_01?_01?");
  auto r = a->and_op(*b);
  EXPECT_TRUE(r->same_repr(*Dlop::from_pyrope("0ub01?_000_0??")));
}

TEST_F(Dlop_test, or_with_minus_one_is_minus_one) {
  // Identity fold: v | -1 == -1, even when v has unknowns.
  auto v       = Dlop::from_pyrope("0sb?1?0");
  auto neg_one = Dlop::create_integer(-1);
  auto r       = v->or_op(*neg_one);
  EXPECT_FALSE(r->has_unknowns());
  EXPECT_TRUE(r->is_known_true());
  // All-ones value reads as -1.
  EXPECT_EQ(r->to_just_i64(), int64_t(-1));
}

TEST_F(Dlop_test, or_unknown_truth_table_across_bits) {
  auto a = Dlop::from_pyrope("0ub111_000_???");
  auto b = Dlop::from_pyrope("0ub01?_01?_01?");
  auto r = a->or_op(*b);
  EXPECT_TRUE(r->same_repr(*Dlop::from_pyrope("0ub111_01?_?1?")));
}

TEST_F(Dlop_test, or_with_all_ones_byte_forces_known) {
  // v | 0xff masks the low byte to known ones; remaining bits stay whatever v
  // says. The whole-byte equality requires the upper bits of v to also be
  // known (here we pick a known-zero value above the byte).
  auto v   = Dlop::from_pyrope("0sb0000000???????");  // 7 unknown bits in low byte
  auto ff  = Dlop::create_integer(0xff);
  auto r   = v->or_op(*ff);
  auto cmp = r->eq_op(*ff);
  EXPECT_TRUE(cmp->is_known_true());
}

// =========================================================================
// Mux / Hotmux / LUT tests (computing cells mirrored from livehd cell.*)
// =========================================================================
TEST_F(Dlop_test, sum_op_adds_a_subtracts_b) {
  auto                         a0 = Dlop::create_integer(10);
  auto                         a1 = Dlop::create_integer(3);
  auto                         b0 = Dlop::create_integer(4);
  std::vector<spool_ptr<Dlop>> a{a0, a1};
  std::vector<spool_ptr<Dlop>> b{b0};

  EXPECT_EQ(Dlop::sum_op(a, b)->to_just_i64(), 9);
  EXPECT_EQ(Dlop::sum_op({Dlop::create_integer(1), Dlop::create_integer(2)}, {})->to_just_i64(), 3);
}

TEST_F(Dlop_test, mux_known_select) {
  auto                         v0 = Dlop::from_pyrope("0x11");
  auto                         v1 = Dlop::from_pyrope("0x22");
  auto                         v2 = Dlop::from_pyrope("0x33");
  std::vector<spool_ptr<Dlop>> vals{v0, v1, v2};

  EXPECT_EQ(Dlop::mux_op(*Dlop::create_integer(0), vals)->to_just_i64(), 0x11);
  EXPECT_EQ(Dlop::mux_op(*Dlop::create_integer(2), vals)->to_just_i64(), 0x33);
  // Out-of-range known selector -> invalid.
  EXPECT_TRUE(Dlop::mux_op(*Dlop::create_integer(9), vals)->is_invalid());
}

TEST_F(Dlop_test, mux_condition_and_heterogeneous_arms) {
  auto                         narrow = Dlop::create_integer(3);
  auto                         wide   = Dlop::from_pyrope("0ux123456789abcdef0123");
  std::vector<spool_ptr<Dlop>> vals{narrow, wide};

  EXPECT_TRUE(Dlop::mux_op(*Dlop::create_integer(0), vals)->same_repr(*narrow));
  EXPECT_TRUE(Dlop::mux_op(*Dlop::create_integer(128), vals)->same_repr(*wide));

  // With no known-set selector bit, zero and nonzero are both reachable. The
  // ternary merge must retain the widest candidate carrier.
  auto unknown = Dlop::mux_op(*Dlop::from_pyrope("0ub?0000000"), vals);
  EXPECT_TRUE(unknown->has_unknowns());
  EXPECT_GE(unknown->get_signed_bits(), wide->get_signed_bits());
}

TEST_F(Dlop_test, mux_unknown_select_merges) {
  // sel selects index 0 or 1; the two values agree on every bit except bit 3,
  // so the merge keeps bits 0..2 known and marks bit 3 unknown.
  auto                         v0 = Dlop::from_pyrope("0x0f");  // 0ub0_1111
  auto                         v1 = Dlop::from_pyrope("0x07");  // 0ub0_0111
  std::vector<spool_ptr<Dlop>> vals{v0, v1};

  auto r = Dlop::mux_op(*Dlop::from_pyrope("0ub?"), vals);
  EXPECT_TRUE(r->has_unknowns());
  EXPECT_TRUE(r->same_repr(*Dlop::from_pyrope("0sb0?111")));
}

TEST_F(Dlop_test, hotmux_known_onehot) {
  auto v0  = Dlop::from_pyrope("0x11");
  auto v1  = Dlop::from_pyrope("0x22");
  auto v2  = Dlop::from_pyrope("0x33");
  auto on  = Dlop::create_integer(1);
  auto off = Dlop::create_integer(0);

  // (control, value) pairs: the arm whose control is set claims the result.
  EXPECT_EQ(Dlop::hotmux_op({on, v0, off, v1, off, v2})->to_just_i64(), 0x11);
  EXPECT_EQ(Dlop::hotmux_op({off, v0, on, v1, off, v2})->to_just_i64(), 0x22);
  EXPECT_EQ(Dlop::hotmux_op({off, v0, off, v1, on, v2})->to_just_i64(), 0x33);

  // A control is ACTIVE when NON-ZERO, not when it equals 1.
  EXPECT_EQ(Dlop::hotmux_op({off, v0, Dlop::create_integer(2), v1})->to_just_i64(), 0x22);
}

TEST_F(Dlop_test, hotmux_all_controls_zero) {
  auto v0  = Dlop::from_pyrope("0x11");
  auto v1  = Dlop::from_pyrope("0x22");
  auto def = Dlop::from_pyrope("0x33");
  auto off = Dlop::create_integer(0);

  // All-zero is a LEGAL state (a `unique if` with no `else`), not invalid():
  // an odd pin list ends in the default, an even one reads 0.
  EXPECT_EQ(Dlop::hotmux_op({off, v0, off, v1, def})->to_just_i64(), 0x33);
  EXPECT_EQ(Dlop::hotmux_op({off, v0, off, v1})->to_just_i64(), 0);
}

TEST_F(Dlop_test, hotmux_heterogeneous_arms_preserve_selected_width) {
  auto narrow = Dlop::create_integer(3);
  auto wide   = Dlop::from_pyrope("0ux123456789abcdef0123");
  auto on     = Dlop::create_integer(1);
  auto off    = Dlop::create_integer(0);

  EXPECT_TRUE(Dlop::hotmux_op({off, narrow, on, wide})->same_repr(*wide));
}

TEST_F(Dlop_test, hotmux_known_control_beats_unknown_control) {
  // Arm 1's control is known set; one-hot guarantees arm 0's unknown control is
  // 0, so v1 is picked outright rather than merged.
  auto v0  = Dlop::from_pyrope("0x11");
  auto v1  = Dlop::from_pyrope("0x22");
  auto unk = Dlop::unknown(1);
  auto on  = Dlop::create_integer(1);

  EXPECT_EQ(Dlop::hotmux_op({unk, v0, on, v1})->to_just_i64(), 0x22);
}

TEST_F(Dlop_test, hotmux_unknown_control_merges_with_the_default) {
  auto v0  = Dlop::from_pyrope("0x0f");
  auto v1  = Dlop::from_pyrope("0x07");
  auto unk = Dlop::unknown(1);
  auto off = Dlop::create_integer(0);

  // No control is definitely active, so the unknown arm and the all-zero
  // result (here the trailing default v1) are ternary-merged.
  auto r = Dlop::hotmux_op({unk, v0, v1});
  EXPECT_TRUE(r->has_unknowns());
  EXPECT_TRUE(r->same_repr(*Dlop::from_pyrope("0sb0?111")));

  // A known-zero control drops its arm out of the merge entirely.
  EXPECT_TRUE(Dlop::hotmux_op({off, v0, unk, v1, v1})->same_repr(*v1));
}

TEST_F(Dlop_test, lut_known_addr) {
  auto table = Dlop::from_pyrope("0ub1010");  // bit0=0 bit1=1 bit2=0 bit3=1

  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::create_integer(0))->is_known_false());
  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::create_integer(1))->is_known_true());
  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::create_integer(2))->is_known_false());
  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::create_integer(3))->is_known_true());
}

TEST_F(Dlop_test, lut_unknown_addr) {
  // table bits 0 and 1 are both 0 -> a ?-low-bit address still folds to false.
  auto table = Dlop::from_pyrope("0ub1100");  // bit0=0 bit1=0 bit2=1 bit3=1
  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::from_pyrope("0ub?"))->is_known_false());
  // index in {2,3}: both table bits are 1 -> folds to true.
  EXPECT_TRUE(Dlop::lut_op(*table, *Dlop::from_pyrope("0ub1?"))->is_known_true());
  // reachable table bits disagree (bit0=0, bit1=1) -> unknown.
  auto mixed = Dlop::from_pyrope("0ub1010");
  EXPECT_TRUE(Dlop::lut_op(*mixed, *Dlop::from_pyrope("0ub?"))->has_unknowns());
}

// =========================================================================
// Storage layout tests — the 16-byte Dlop relies on three encodings: Zero
// (known value, extra implicit 0), Mirror (fully unknown, extra == base),
// and Heap (multi-word or mixed known/unknown). These tests pin the design
// goal: the common cases (int < 64 bits, bool, nil, 0sb?) never touch the
// heap, and representation changes never change the observable value.
// =========================================================================
TEST_F(Dlop_test, layout_is_16_bytes) { EXPECT_EQ(sizeof(Dlop), 16u); }

TEST_F(Dlop_test, common_values_stay_inline) {
  EXPECT_FALSE(Dlop::create_integer(0)->on_heap());
  EXPECT_FALSE(Dlop::create_integer(42)->on_heap());
  EXPECT_FALSE(Dlop::create_integer(-1)->on_heap());
  EXPECT_FALSE(Dlop::create_integer(INT64_MAX)->on_heap());
  EXPECT_FALSE(Dlop::create_bool(true)->on_heap());
  EXPECT_FALSE(Dlop::nil()->on_heap());
  EXPECT_FALSE(Dlop::invalid()->on_heap());
  EXPECT_FALSE(Dlop::from_pyrope("0xdeadbeef")->on_heap());
}

TEST_F(Dlop_test, fully_unknown_values_stay_inline) {
  // The fully-unknown family satisfies extra == base (Mirror): no heap.
  auto q = Dlop::from_pyrope("0sb?");
  EXPECT_FALSE(q->on_heap());
  EXPECT_TRUE(q->has_unknowns());
  EXPECT_TRUE(Dlop::from_pyrope(q->to_pyrope())->same_repr(*q));  // pyrope round-trip

  EXPECT_FALSE(Dlop::unknown(1)->on_heap());
  EXPECT_FALSE(Dlop::unknown(20)->on_heap());
  EXPECT_FALSE(Dlop::unknown(63)->on_heap());
  EXPECT_FALSE(Dlop::unknown_bool()->on_heap());

  // Ops over fully-unknown inline values keep the encoding inline.
  auto sum = q->add_op(Dlop::create_integer(0));
  EXPECT_FALSE(sum->on_heap());
  EXPECT_TRUE(sum->has_unknowns());
}

TEST_F(Dlop_test, mixed_unknowns_round_trip_through_heap) {
  // Mixed known/unknown bits need real extra storage; value must be intact.
  auto m = Dlop::from_pyrope("0sb?1");
  EXPECT_TRUE(m->on_heap());
  EXPECT_TRUE(m->has_unknowns());
  EXPECT_TRUE(m->bit_test(0));
  EXPECT_FALSE(m->unknown_bit_test(0));
  EXPECT_TRUE(m->unknown_bit_test(1));
  EXPECT_TRUE(Dlop::from_pyrope(m->to_pyrope())->same_repr(*m));  // pyrope round-trip

  // serialize/unserialize must preserve the mixed pattern.
  auto rt = Dlop::unserialize(m->serialize());
  EXPECT_TRUE(rt->same_repr(*m));
}

TEST_F(Dlop_test, normalize_reclaims_inline_storage) {
  // A wide value shrunk back into one word ends up inline again.
  auto wide = Dlop::from_pyrope("0x1_0000_0000_0000_0000_0000_0000");  // 97 bits
  EXPECT_TRUE(wide->on_heap());
  auto small = wide->sra_op(*Dlop::create_integer(96));
  EXPECT_FALSE(small->on_heap());
  EXPECT_EQ(small->to_just_i64(), 1);

  // A mixed-unknown value whose unknowns get masked away collapses to known
  // (and back inline): 0sb?1 & 0b1 == 1-bit known.
  auto m   = Dlop::from_pyrope("0sb?1");
  auto one = Dlop::create_integer(1);
  auto r   = m->and_op(one);
  EXPECT_FALSE(r->has_unknowns());
  EXPECT_TRUE(r->is_known_true());
}

TEST_F(Dlop_test, copies_preserve_storage_and_value) {
  auto check_copy = [](const char* txt) {
    auto src = Dlop::from_pyrope(txt);
    Dlop a(*src);  // copy ctor
    Dlop b;
    b = a;                 // copy assign
    Dlop c(std::move(a));  // move ctor
    EXPECT_TRUE(b.same_repr(*src)) << txt;
    EXPECT_TRUE(c.same_repr(*src)) << txt;
    EXPECT_EQ(c.to_pyrope(), src->to_pyrope()) << txt;
  };
  check_copy("42");
  check_copy("0sb?");
  check_copy("0sb?1");
  check_copy("0x1234_5678_9abc_def0_1234_5678");
  check_copy("'hello world, long string'");
}

// Regression: init_unknown produced an unbounded, sign-negative unknown when the
// width was a multiple of 64. unknown(N) must be N unknown low bits with a
// known-0 sign, like unknown(1..63).
TEST_F(Dlop_test, unknown_multiple_of_64_is_non_negative) {
  EXPECT_FALSE(Dlop::unknown(64)->is_negative());
  EXPECT_TRUE(Dlop::unknown(64)->has_unknowns());
  EXPECT_FALSE(Dlop::unknown(128)->is_negative());
  EXPECT_TRUE(Dlop::unknown(128)->has_unknowns());
  // unknown_positive(N) calls init_unknown(N-1); N=65 hits the boundary.
  EXPECT_FALSE(Dlop::unknown_positive(65)->is_negative());
  EXPECT_FALSE(Dlop::unknown_positive(129)->is_negative());
}

TEST_F(Dlop_test, unknown_integer_and_negative_field_sign_extensions) {
  auto any = Dlop::unknown();
  for (int bit : {0, 1, 63, 64, 127, 128, 1024}) {
    EXPECT_TRUE(any->unknown_bit_test(bit));
  }
  for (int width : {1, 4, 63, 64, 65, 128}) {
    auto negative = Dlop::unknown_negative(width);
    EXPECT_TRUE(negative->is_negative());
    for (int bit = 0; bit < width + 65; ++bit) {
      EXPECT_EQ(negative->unknown_bit_test(bit), bit < width - 1);
      if (bit >= width - 1) {
        EXPECT_TRUE(negative->bit_test(bit));
      }
    }
  }
}

// Regression: adjust_bits leaked the high word when `amount` was a multiple of
// 64 (top_bit==0 was skipped). bit 64 must be dropped, leaving the low 64 bits.
TEST_F(Dlop_test, adjust_bits_multiple_of_64_clears_high_word) {
  auto v = Dlop::from_pyrope("0x1_0000_0000_0000_00FF");  // (1<<64) | 0xFF, 65 bits
  EXPECT_TRUE(v->on_heap());
  auto a = v->adjust_bits(64);  // top_word=1, top_bit=0 — the leak case
  EXPECT_EQ(a->to_just_i64(), 0xFF);
  EXPECT_FALSE(a->is_negative());
}

// Regression: no-arg unsigned_pattern_op() dropped the unknown plane on a negative
// operand (zero_extra). The magnitude must keep the source's unknown bits.
TEST_F(Dlop_test, get_mask_op_preserves_unknowns_on_negative) {
  auto v = Dlop::from_pyrope("0sb1?0");  // negative, bit 1 unknown
  ASSERT_TRUE(v->is_negative());
  ASSERT_TRUE(v->has_unknowns());
  auto mag = v->unsigned_pattern_op();
  EXPECT_TRUE(mag->has_unknowns());  // unknown preserved (was lost before the fix)
  EXPECT_FALSE(mag->is_negative());  // magnitude is the unsigned bit pattern
}

// Regression: bit_test/unknown_bit_test indexed [-1] on a size==0 (nil) value.
TEST_F(Dlop_test, bit_test_on_nil_does_not_read_oob) {
  auto n = Dlop::nil();
  EXPECT_FALSE(n->bit_test(0));
  EXPECT_FALSE(n->bit_test(5));
  EXPECT_FALSE(n->unknown_bit_test(0));
  EXPECT_FALSE(n->unknown_bit_test(99));
}

TEST_F(Dlop_test, destination_fill) {
  const auto& fill = Dlop::from_pyrope_cached("0b?");
  ASSERT_TRUE(fill.has_unknowns());
  EXPECT_TRUE(fill.unknown_bit_test(0));
  EXPECT_TRUE(fill.unknown_bit_test(137));
  const auto bounded = fill.and_op(*Dlop::get_mask_value(137));
  EXPECT_TRUE(bounded->unknown_bit_test(136));
  EXPECT_FALSE(bounded->unknown_bit_test(137));
  for (auto spelling : {"0b1", "0b??", "0b10?", "0B?", "-0b?"}) {
    EXPECT_THROW(Dlop::from_pyrope(spelling), std::runtime_error);
  }
}

// The signed/unsigned binary prefixes are the full 0sb / 0ub. A bare/short 0s or
// 0u must error cleanly, not read the base char past the string_view. The views
// below exclude the 'b' that continues in the backing buffer, exercising the
// out-of-bounds path the bounds check now guards.
TEST_F(Dlop_test, from_pyrope_short_sign_prefix_rejected) {
  EXPECT_THROW(Dlop::from_pyrope(std::string_view{"0sb", 2}), std::runtime_error);  // "0s"
  EXPECT_THROW(Dlop::from_pyrope(std::string_view{"0ub", 2}), std::runtime_error);  // "0u"
  EXPECT_THROW(Dlop::from_pyrope("0s"), std::runtime_error);
  EXPECT_THROW(Dlop::from_pyrope("0u"), std::runtime_error);
  // The full binary prefixes still parse.
  EXPECT_EQ(Dlop::from_pyrope("0sb1010")->to_just_i64(), -6);
  EXPECT_EQ(Dlop::from_pyrope("0ub1010")->to_just_i64(), 10);
}

// =========================================================================
// Word-batched wide-literal parsing (the hex/binary heap paths in
// init_from_pyrope / init_from_binary) must agree with the per-digit inline
// path. Leading zeros widen the string past one word — forcing the batched
// path — without changing the value, so short vs long spellings of the same
// value are a direct differential check.
// =========================================================================
TEST_F(Dlop_test, wide_hex_word_batch_matches_short_parse) {
  auto short_v = Dlop::from_pyrope("0xdeadbeef");
  auto long_v  = Dlop::from_pyrope("0x00000000000000000000000000deadbeef");
  EXPECT_EQ(short_v->to_decimal_string(), long_v->to_decimal_string());
  EXPECT_EQ(long_v->popcount(), short_v->popcount());

  // '_' separators + a value that lands exactly on a word boundary (2^64).
  auto u1 = Dlop::from_pyrope("0x1_0000_0000_0000_0000");
  EXPECT_EQ(u1->to_decimal_string(), "18446744073709551616");
  EXPECT_TRUE(u1->bit_test(64));
  EXPECT_FALSE(u1->bit_test(63));
  EXPECT_EQ(u1->popcount(), 1);

  // v2prp-style contiguous range mask: ((1 << 1304) - 1) built arithmetically
  // must round-trip through its own to_pyrope render (parsed by the batch).
  auto one  = Dlop::create_integer(1);
  auto wid  = Dlop::create_integer(1304);
  auto mask = one->shl_op(*wid)->sub_op(*one);
  auto rt   = Dlop::from_pyrope(mask->to_pyrope());
  EXPECT_EQ(rt->popcount(), 1304);
  EXPECT_EQ(mask->to_decimal_string(), rt->to_decimal_string());

  // Odd digit count exercises the partial-word tail.
  auto odd = Dlop::from_pyrope("0x1ffffffffffffffff");  // 65 bits
  EXPECT_EQ(odd->popcount(), 65);
  EXPECT_TRUE(odd->bit_test(64));
  EXPECT_FALSE(odd->bit_test(65));

  // Negative wide hex keeps the shared negate tail.
  auto neg = Dlop::from_pyrope("-0x10000000000000000");
  EXPECT_EQ(neg->to_decimal_string(), "-18446744073709551616");
}

TEST_F(Dlop_test, wide_binary_word_batch_matches_short_parse) {
  // Zero-padding past one word: same value, batched path.
  std::string long_txt = "0ub";
  long_txt.append(80, '0');
  long_txt += "1010";
  EXPECT_EQ(Dlop::from_pyrope(long_txt)->to_just_i64(), 10);

  // Signed leading-1: 65 ones across the word boundary is exactly -1.
  std::string ones65 = "0sb";
  ones65.append(65, '1');
  EXPECT_EQ(Dlop::from_pyrope(ones65)->to_decimal_string(), "-1");

  // Signed sign-extension of a wide non-trivial pattern: 0sb1 then 64 zeros
  // is -(2^64).
  std::string s1z64 = "0sb1";
  s1z64.append(64, '0');
  EXPECT_EQ(Dlop::from_pyrope(s1z64)->to_decimal_string(), "-18446744073709551616");

  // Unknown bits survive the batch and round-trip through to_pyrope.
  std::string unk = "0ub1";
  unk.append(70, '?');
  auto uv = Dlop::from_pyrope(unk);
  EXPECT_TRUE(uv->has_unknowns());
  EXPECT_TRUE(uv->unknown_bit_test(0));
  EXPECT_TRUE(uv->unknown_bit_test(69));
  EXPECT_FALSE(uv->unknown_bit_test(70));
  EXPECT_TRUE(uv->bit_test(70));
  auto uv_rt = Dlop::from_pyrope(uv->to_pyrope());
  EXPECT_EQ(uv_rt->to_pyrope(), uv->to_pyrope());

  // Signed unknown sign bit: '?' extends BOTH planes past the literal width.
  std::string sunk = "0sb?";
  sunk.append(64, '0');
  sunk    += "1";
  auto sv  = Dlop::from_pyrope(sunk);
  EXPECT_TRUE(sv->has_unknowns());
  EXPECT_TRUE(sv->bit_test(0));
  EXPECT_TRUE(sv->unknown_bit_test(65));
  EXPECT_TRUE(sv->unknown_bit_test(200));
  EXPECT_FALSE(sv->unknown_bit_test(3));

  // '_' separators inside a wide pattern.
  std::string sep = "0ub1_";
  sep.append(63, '0');
  sep       += "_1";
  auto sepv  = Dlop::from_pyrope(sep);
  EXPECT_EQ(sepv->popcount(), 2);
  EXPECT_TRUE(sepv->bit_test(0));
  EXPECT_TRUE(sepv->bit_test(64));
}

TEST_F(Dlop_test, range_masks_preserve_both_planes_across_words) {
  for (const auto& text : {std::string("0sb?10?01"),
                           std::string("0sb101?10"),
                           std::string("0ub") + std::string(1008, '?'),
                           std::string("0x123456789abcdef")}) {
    auto base        = Dlop::from_pyrope(text);
    auto replacement = Dlop::from_pyrope("0sb?01?10");
    for (int lo : {0, 1, 31, 63, 64, 65, 127, 361}) {
      for (int width : {1, 2, 63, 64, 65, 129, 361}) {
        SCOPED_TRACE(text + ":" + std::to_string(lo) + ":" + std::to_string(width));
        auto selected = base->get_mask_op_opt(lo, lo + width);
        auto changed  = base->set_mask_op_opt(lo, lo + width, *replacement);
        ASSERT_FALSE(selected->is_nil());
        ASSERT_FALSE(changed->is_nil());
        for (int bit = 0; bit < width; ++bit) {
          EXPECT_EQ(selected->unknown_bit_test(bit), base->unknown_bit_test(lo + bit)) << text << ":" << lo << ":" << width;
          if (!base->unknown_bit_test(lo + bit)) {
            EXPECT_EQ(selected->bit_test(bit), base->bit_test(lo + bit));
          }
        }
        // A one-bit unknown has the historical signed unknown spelling.
        if (width > 1 || !selected->has_unknowns()) {
          EXPECT_FALSE(selected->is_negative());
          EXPECT_FALSE(selected->bit_test(width));
          EXPECT_FALSE(selected->unknown_bit_test(width));
        }
        for (int bit = 0; bit < std::max(1100, lo + width + 65); ++bit) {
          const bool  inserted = bit >= lo && bit < lo + width;
          const auto& source   = inserted ? *replacement : *base;
          const int   offset   = inserted ? bit - lo : bit;
          EXPECT_EQ(changed->unknown_bit_test(bit), source.unknown_bit_test(offset)) << "bit " << bit;
          if (!source.unknown_bit_test(offset)) {
            EXPECT_EQ(changed->bit_test(bit), source.bit_test(offset));
          }
        }
      }
    }
  }
}
