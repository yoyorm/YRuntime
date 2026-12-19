#include <catch2/catch_test_macros.hpp>

#include <yr/core/assert.h>
#include <yr/core/object_id.h>
#include <yr/core/string_id.h>
#include <yr/core/string_interner.h>
#include <yr/object/object.h>
#include <yr/object/variant.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>

namespace {

  using yr::core::ObjectID;
  using yr::core::StringId;
  using yr::core::StringInterner;
  using yr::math::Vec3;
  using yr::obj::Array;
  using yr::obj::Dict;
  using yr::obj::Variant;

  class TestObject final : public yr::obj::Object {};

  Dict makeDict(std::initializer_list<std::pair<StringId, Variant>> entries) {
    return Dict(entries);
  }

#if YR_ENABLE_ASSERTS
  int g_assertCount = 0;

  yr::core::AssertAction countingHandler(const yr::core::AssertInfo&) noexcept {
    ++g_assertCount;
    return yr::core::AssertAction::kContinue;
  }
#endif

} // namespace

// ============================================================================
// 编译期契约：含堆成员后不再平凡，但必须可拷贝/移动/赋值且禁 int 隐式提升
// ============================================================================
static_assert(!std::is_trivially_copyable_v<Variant>);
static_assert(!std::is_trivially_destructible_v<Variant>);
static_assert(std::is_copy_constructible_v<Variant>);
static_assert(std::is_move_constructible_v<Variant>);
static_assert(std::is_copy_assignable_v<Variant>);
static_assert(std::is_move_assignable_v<Variant>);

static_assert(std::is_constructible_v<Variant, bool>);
static_assert(std::is_constructible_v<Variant, std::int64_t>);
static_assert(std::is_constructible_v<Variant, double>);
static_assert(std::is_constructible_v<Variant, StringId>);
static_assert(std::is_constructible_v<Variant, ObjectID>);
static_assert(!std::is_constructible_v<Variant, int>);
static_assert(std::is_constructible_v<Variant, std::string>);
static_assert(std::is_constructible_v<Variant, Array>);
static_assert(std::is_constructible_v<Variant, Dict>);
static_assert(std::is_constructible_v<Variant, Vec3>);
static_assert(std::is_convertible_v<std::int64_t, Variant>);

TEST_CASE("variant: 默认 null 与基础值类型构造往返", "[object][variant]") {
  const Variant empty;
  CHECK(empty.type() == Variant::Type::kNull);
  CHECK(empty.isNil());
  CHECK_FALSE(empty.is<bool>());
  CHECK_FALSE(empty.is<std::int64_t>());

  const Variant b(true);
  CHECK(b.type() == Variant::Type::kBool);
  CHECK(b.is<bool>());
  CHECK(b.as<bool>());
  CHECK(b.tryAs<bool>().value());

  const Variant i(std::int64_t{-7});
  CHECK(i.type() == Variant::Type::kInt);
  CHECK(i.is<std::int64_t>());
  CHECK(i.as<std::int64_t>() == -7);
  CHECK(i.tryAs<std::int64_t>().value() == -7);

  const Variant d(3.25);
  CHECK(d.type() == Variant::Type::kFloat);
  CHECK(d.is<double>());
  CHECK(d.as<double>() == 3.25);
  CHECK(d.tryAs<double>().value() == 3.25);

  StringInterner& interner = yr::core::globalStringInterner();
  const StringId player = interner.intern("variant_test_player");
  const Variant sid(player);
  REQUIRE(player.valid());
  CHECK(sid.type() == Variant::Type::kStringId);
  CHECK(sid.is<StringId>());
  CHECK(sid.as<StringId>() == player);
  CHECK(sid.tryAs<StringId>().value() == player);

  const TestObject object;
  const ObjectID id = object.id();
  const Variant oid(id);
  REQUIRE(id.valid());
  CHECK(oid.type() == Variant::Type::kObjectID);
  CHECK(oid.is<ObjectID>());
  CHECK(oid.as<ObjectID>() == id);
  CHECK(oid.tryAs<ObjectID>().value() == id);

  const Variant vec(Vec3(1.0F, 2.0F, 3.0F));
  CHECK(vec.type() == Variant::Type::kVec3);
  CHECK(vec.is<Vec3>());
  CHECK(vec.tryAs<Vec3>().has_value());
  CHECK(vec.as<Vec3>() == Vec3(1.0F, 2.0F, 3.0F));
}

TEST_CASE("variant: 拷贝、移动、set 与 reset", "[object][variant]") {
  const Variant original(std::int64_t{11});
  Variant copy = original;
  CHECK(copy == original);
  copy.set(std::int64_t{22});
  CHECK(copy.as<std::int64_t>() == 22);
  CHECK(original.as<std::int64_t>() == 11);

  Variant source(Vec3(1.0F, 2.0F, 3.0F));
  Variant moved = std::move(source);
  CHECK(moved.type() == Variant::Type::kVec3);
  CHECK(moved.as<Vec3>() == Vec3(1.0F, 2.0F, 3.0F));

  moved.set(true);
  CHECK(moved.type() == Variant::Type::kBool);
  CHECK(moved.as<bool>());

  moved.set(1.25);
  CHECK(moved.type() == Variant::Type::kFloat);
  CHECK(moved.as<double>() == 1.25);

  moved.reset();
  CHECK(moved.type() == Variant::Type::kNull);
  CHECK(moved.isNil());
}

TEST_CASE("variant: 类型查询与失配处理（tryAs 无断言 / as 触发断言）", "[object][variant][assert]") {
  const Variant value(std::int64_t{5});
  CHECK(value.is<std::int64_t>());
  CHECK_FALSE(value.is<bool>());
  CHECK_FALSE(value.is<double>());
  CHECK_FALSE(value.is<StringId>());
  CHECK_FALSE(value.is<ObjectID>());

#if YR_ENABLE_ASSERTS
  g_assertCount = 0;
  yr::core::setAssertHandler(countingHandler);
#endif
  CHECK_FALSE(value.tryAs<double>().has_value());
  CHECK_FALSE(value.tryAs<StringId>().has_value());
  CHECK(value.tryAs<std::int64_t>().value() == 5);
#if YR_ENABLE_ASSERTS
  CHECK(g_assertCount == 0);
#endif

  CHECK(value.as<bool>() == false);
  CHECK(value.as<double>() == 0.0);
#if YR_ENABLE_ASSERTS
  CHECK(g_assertCount == 2);
  yr::core::setAssertHandler(nullptr);
#endif
}

TEST_CASE("variant: 相等比较严格区分类型与身份", "[object][variant]") {
  CHECK(Variant{} == Variant{});
  CHECK_FALSE(Variant{} != Variant{});

  CHECK(Variant(std::int64_t{3}) == Variant(std::int64_t{3}));
  CHECK(Variant(std::int64_t{3}) != Variant(std::int64_t{4}));
  CHECK(Variant(true) == Variant(true));
  CHECK(Variant(true) != Variant(false));
  CHECK(Variant(1.5) == Variant(1.5));
  CHECK(Variant(1.5) != Variant(2.5));
  CHECK(Variant(Vec3(1.0F, 2.0F, 3.0F)) == Variant(Vec3(1.0F, 2.0F, 3.0F)));
  CHECK(Variant(Vec3(1.0F, 2.0F, 3.0F)) != Variant(Vec3(1.0F, 2.0F, 4.0F)));

  CHECK_FALSE(Variant(true) == Variant(std::int64_t{1}));
  CHECK_FALSE(Variant(std::int64_t{1}) == Variant(1.0));
  CHECK(Variant(std::int64_t{1}) != Variant(1.0));
  CHECK_FALSE(Variant{} == Variant(std::int64_t{0}));
  CHECK_FALSE(Variant(Vec3(1.0F, 2.0F, 3.0F)) == Variant(std::int64_t{1}));

  StringInterner& interner = yr::core::globalStringInterner();
  const StringId player = interner.intern("variant_eq_player");
  const StringId enemy = interner.intern("variant_eq_enemy");
  CHECK(Variant(player) == Variant(interner.intern("variant_eq_player")));
  CHECK(Variant(player) != Variant(enemy));
  CHECK(Variant(StringId{}) == Variant(StringId{}));

  const TestObject first;
  const TestObject second;
  CHECK(Variant(first.id()) == Variant(first.id()));
  CHECK(Variant(first.id()) != Variant(second.id()));
}

TEST_CASE("variant: std::string 深拷贝、移动置空、自赋值与 reset", "[object][variant][string]") {
  const Variant original(std::string("hello"));
  CHECK(original.type() == Variant::Type::kString);
  CHECK(original.is<std::string>());
  CHECK(original.as<std::string>() == "hello");
  CHECK(original.tryAs<std::string>().value() == "hello");

  Variant copy = original;
  CHECK(copy == original);
  copy.set(std::string("world"));
  CHECK(copy.as<std::string>() == "world");
  CHECK(original.as<std::string>() == "hello");

  Variant source(std::string("a"));
  Variant target(std::int64_t{1});
  target = source;
  CHECK(target.type() == Variant::Type::kString);
  CHECK(target.as<std::string>() == "a");
  CHECK(source.as<std::string>() == "a");

  Variant moved = std::move(source);
  CHECK(moved.as<std::string>() == "a");
  CHECK(source.isNil());

  Variant& alias = moved;
  moved = alias;
  CHECK(moved.as<std::string>() == "a");

  CHECK(Variant(std::string("same")) == Variant(std::string("same")));
  CHECK(Variant(std::string("same")) != Variant(std::string("diff")));
  CHECK_FALSE(Variant(std::string("1")) == Variant(std::int64_t{1}));

  moved.reset();
  CHECK(moved.isNil());
  CHECK(moved.type() == Variant::Type::kNull);
}

TEST_CASE("variant: Array 递归深拷贝、移动置空、顺序比较与 reset", "[object][variant][array]") {
  const Variant original(Array{Variant(std::int64_t{1}), Variant(std::string("two"))});
  CHECK(original.type() == Variant::Type::kArray);
  CHECK(original.is<Array>());
  CHECK(original.tryAs<Array>().has_value());
  CHECK(original.as<Array>().size() == 2);
  CHECK(original.as<Array>()[0].as<std::int64_t>() == 1);
  CHECK(original.as<Array>()[1].as<std::string>() == "two");

  Variant copy = original;
  CHECK(copy == original);
  Array grown = copy.as<Array>();
  grown.push_back(Variant(std::int64_t{3}));
  copy.set(std::move(grown));
  CHECK(copy.as<Array>().size() == 3);
  CHECK(original.as<Array>().size() == 2);

  Variant moved = std::move(copy);
  CHECK(moved.type() == Variant::Type::kArray);
  CHECK(copy.isNil());

  const Variant oneTwo(Array{Variant(std::int64_t{1}), Variant(std::int64_t{2})});
  const Variant twoOne(Array{Variant(std::int64_t{2}), Variant(std::int64_t{1})});
  const Variant one(Array{Variant(std::int64_t{1})});
  CHECK(oneTwo == Variant(Array{Variant(std::int64_t{1}), Variant(std::int64_t{2})}));
  CHECK(oneTwo != twoOne);
  CHECK(oneTwo != one);
  CHECK_FALSE(oneTwo == Variant(std::string("x")));

  const Variant nested(Array{Array{Variant(std::int64_t{1})}, Array{Variant(std::int64_t{2})}});
  Variant nestedCopy = nested;
  CHECK(nestedCopy == nested);
  CHECK(nestedCopy.as<Array>()[1].as<Array>()[0].as<std::int64_t>() == 2);

  nestedCopy.reset();
  CHECK(nestedCopy.isNil());
  CHECK(nestedCopy.type() == Variant::Type::kNull);
}

TEST_CASE("variant: Dict 保序、递归深拷贝、移动置空、比较与 reset", "[object][variant][dict]") {
  StringInterner& interner = yr::core::globalStringInterner();
  const StringId a = interner.intern("variant_dict_a");
  const StringId b = interner.intern("variant_dict_b");
  const StringId items = interner.intern("variant_dict_items");

  const Variant ba(makeDict({{b, Variant(std::int64_t{2})}, {a, Variant(std::int64_t{1})}}));
  CHECK(ba.type() == Variant::Type::kDict);
  CHECK(ba.is<Dict>());
  CHECK(ba.tryAs<Dict>().has_value());

  const Dict entries = ba.as<Dict>();
  REQUIRE(entries.size() == 2);
  CHECK(entries[0].first == b); // 保序：按插入顺序而非 key 排序
  CHECK(entries[0].second.as<std::int64_t>() == 2);
  CHECK(entries[1].first == a);
  CHECK(entries[1].second.as<std::int64_t>() == 1);

  Variant copy = ba;
  CHECK(copy == ba);
  Dict grown = copy.as<Dict>();
  grown.emplace_back(items, Variant(std::int64_t{3}));
  copy.set(std::move(grown));
  CHECK(copy.as<Dict>().size() == 3);
  CHECK(ba.as<Dict>().size() == 2);

  Variant moved = std::move(copy);
  CHECK(moved.type() == Variant::Type::kDict);
  CHECK(copy.isNil());

  const Variant ab(makeDict({{a, Variant(std::int64_t{1})}, {b, Variant(std::int64_t{2})}}));
  CHECK(ab != ba);
  CHECK(ab != Variant(makeDict({{a, Variant(std::int64_t{1})}, {b, Variant(std::int64_t{9})}})));
  CHECK_FALSE(ab == Variant(std::string("x")));

  const Variant nested(makeDict({{items, Array{Variant(std::int64_t{1}), Variant(std::int64_t{2})}}}));
  Variant nestedCopy = nested;
  CHECK(nestedCopy == nested);
  CHECK(nestedCopy.as<Dict>()[0].second.as<Array>()[1].as<std::int64_t>() == 2);

  nestedCopy.reset();
  CHECK(nestedCopy.isNil());
  CHECK(nestedCopy.type() == Variant::Type::kNull);
}
