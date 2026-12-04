// ISO C Includes

// ISO C++ Includes
#include <functional>
#include <iterator>
#include <memory>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// Google Test Includes
#include <gtest/gtest.h>
#include <gmock/gmock.h>

// Local Includes
#include <collections/btree.hpp>

namespace collections::btree_testing {
    namespace {
        // ── Test Fixtures ───────────────────────────────────────────────────
        class btree_test : public ::testing::Test {};

        class iterator_test : public ::testing::Test {};

        class const_iterator_test : public ::testing::Test {};

        // ── `struct id_compare` Definition ──────────────────────────────────
        // A comparator with state, so a test can tell which instance a
        // btree is holding.
        struct id_compare {
            // ── Fields ──────────────────────────────────────────────────────
            int id;

            // ── Constructors ────────────────────────────────────────────────
            constexpr id_compare() noexcept : id(0) {}

            explicit constexpr id_compare(const int id) noexcept : id(id) {}

            constexpr id_compare(const id_compare&) = default;

            constexpr id_compare(id_compare&&) noexcept = default;

            // ── Destructor ──────────────────────────────────────────────────
            constexpr ~id_compare() noexcept = default;

            // ── Operators ───────────────────────────────────────────────────
            constexpr auto operator=(
                const id_compare&
            ) -> id_compare& = default;

            constexpr auto operator=(
                id_compare&&
            ) -> id_compare& = default;

            [[nodiscard]]
            constexpr auto operator==(
                const id_compare&
            ) const noexcept -> bool = default;

            [[nodiscard]]
            constexpr auto operator<=>(
                const id_compare&
            ) const noexcept = default;

            [[nodiscard]]
            constexpr auto operator()(
                const int lhs,
                const int rhs
            ) const noexcept -> bool { return lhs < rhs; }
        };

        // ── `struct id_allocator` Definition ────────────────────────────────
        // An allocator with state. Unlike `std::allocator`, two of these
        // only compare equal when their ids match, so a test can tell which
        // instance a btree is holding.
        template<typename T>
        struct id_allocator {
            // ── Aliases ─────────────────────────────────────────────────────────
            using value_type = T;

            // ── Fields ──────────────────────────────────────────────────────────
            int id;

            // ── Constructors ────────────────────────────────────────────────────
            constexpr id_allocator() noexcept : id(0) {}

            explicit constexpr id_allocator(const int id) noexcept : id(id) {}

            // Needed so the btree can rebind this to its node type and back.
            template<typename U>
            explicit constexpr id_allocator(
                const id_allocator<U>& other
            ) noexcept : id(other.id) {}

            constexpr id_allocator(const id_allocator&) = default;

            constexpr id_allocator(id_allocator&&) noexcept = default;

            // ── Operators ───────────────────────────────────────────────────
            constexpr auto operator=(
                const id_allocator&
            ) -> id_allocator& = default;

            constexpr auto operator=(
                id_allocator&&
            ) noexcept -> id_allocator& = default;

            [[nodiscard]]
            constexpr auto operator==(
                const id_allocator&
            ) const noexcept -> bool = default;

            [[nodiscard]]
            constexpr auto operator<=>(
                const id_allocator&
            ) const noexcept = default;

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto allocate(const std::size_t n) -> value_type* {
                return std::allocator<value_type>().allocate(n);
            }

            constexpr void deallocate(
                value_type* const p,
                const std::size_t n
            ) noexcept {
                std::allocator<value_type>().deallocate(p, n);
            }
        };

        // ── Functions ───────────────────────────────────────────────────────
        // Collects a btree's elements in iteration order.
        template<typename Tree>
        [[nodiscard]]
        constexpr auto to_vector(
            const Tree& tree
        ) -> std::vector<typename Tree::value_type> {
            return {tree.begin(), tree.end()};
        }

        // ── Constants ───────────────────────────────────────────────────────
        // Unsorted input with no repeated values.
        constexpr int distinct_ints[] = {5, 3, 8, 1, 4};

        // Unsorted input where some values repeat.
        constexpr int repeated_ints[] = {2, 1, 2, 3, 1, 3};

        constexpr std::string_view words[] = {"pear", "apple", "fig"};
    } // namespace

    // ── btree Tests ─────────────────────────────────────────────────────────
    namespace btree {
        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(btree_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<collections::btree<int>>
            );

            static_assert(
                std::is_default_constructible_v<
                    collections::btree<std::string>
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                    collections::btree<int>
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                    collections::btree<std::string>
                >
            );

            static_assert(collections::btree<int>().size() == 0);

            static_assert(collections::btree<std::string>().size() == 0);

            static_assert(collections::btree<int>().empty());

            static_assert(collections::btree<std::string>().empty());

            static_assert(
                collections::btree<int>().get_allocator() ==
                std::allocator<int>()
            );

            static_assert(
                collections::btree<std::string>().get_allocator() ==
                std::allocator<std::string>()
            );

            static_assert(
                !collections::btree<int>().minimum().has_value()
            );

            static_assert(
                !collections::btree<int>().maximum().has_value()
            );

            SUCCEED();
        }

        TEST_F(btree_test, constructors__compare_and_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const std::less<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const std::less<std::string>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const std::less<int>&,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const std::less<std::string>&,
                    const std::allocator<std::string>&
                >
            );

            static_assert(
                !std::is_convertible_v<
                    std::less<int>,
                    collections::btree<int>
                >
            );

            static_assert(
                !std::is_convertible_v<
                    std::less<std::string>,
                    collections::btree<std::string>
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int, std::greater<int>>,
                    const std::greater<int>&
                >
            );

            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    const std::greater<int>&
                >
            );

            static_assert(
                collections::btree<int>(std::less<int>()).size() == 0
            );

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>()
                ).size() == 0
            );

            static_assert(collections::btree<int>(std::less<int>()).empty());

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>()
                ).empty()
            );

            static_assert(
                collections::btree<int>(std::less<int>()).get_allocator() ==
                std::allocator<int>()
            );

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>()
                ).get_allocator() == std::allocator<std::string>()
            );

            static_assert(
                !collections::btree<int>(
                    std::less<int>()
                ).minimum().has_value()
            );

            static_assert(
                !collections::btree<int>(
                    std::less<int>()
                ).maximum().has_value()
            );

            static_assert(
                collections::btree<int>(
                    std::less<int>(),
                    std::allocator<int>()
                ).size() == 0
            );

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>(),
                    std::allocator<std::string>()
                ).size() == 0
            );

            static_assert(
                collections::btree<int>(
                    std::less<int>(),
                    std::allocator<int>()
                ).empty()
            );

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>(),
                    std::allocator<std::string>()
                ).empty()
            );

            static_assert(
                collections::btree<int>(
                    std::less<int>(),
                    std::allocator<int>()
                ).get_allocator() == std::allocator<int>()
            );

            static_assert(
                collections::btree<std::string>(
                    std::less<std::string>(),
                    std::allocator<std::string>()
                ).get_allocator() == std::allocator<std::string>()
            );

            static_assert(
                !collections::btree<int>(
                    std::less<int>(),
                    std::allocator<int>()
                ).minimum().has_value()
            );

            static_assert(
                !collections::btree<int>(
                    std::less<int>(),
                    std::allocator<int>()
                ).maximum().has_value()
            );

            static_assert(
                collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                ).empty()
            );

            SUCCEED();
        }

        TEST_F(btree_test, constructors__alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const std::allocator<std::string>&
                >
            );

            static_assert(
                !std::is_convertible_v<
                    std::allocator<int>,
                    collections::btree<int>
                >
            );

            static_assert(
                !std::is_convertible_v<
                    std::allocator<std::string>,
                    collections::btree<std::string>
                >
            );

            static_assert(
                collections::btree<int>(std::allocator<int>()).size() == 0
            );

            static_assert(
                collections::btree<std::string>(
                    std::allocator<std::string>()
                ).size() == 0
            );

            static_assert(
                collections::btree<int>(std::allocator<int>()).empty()
            );

            static_assert(
                collections::btree<std::string>(
                    std::allocator<std::string>()
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::allocator<int>()
                ).minimum().has_value()
            );

            static_assert(
                !collections::btree<int>(
                    std::allocator<int>()
                ).maximum().has_value()
            );

            static_assert(
                collections::btree<int>(
                    std::allocator<int>()
                ).get_allocator() == std::allocator<int>()
            );

            static_assert(
                collections::btree<std::string>(
                    std::allocator<std::string>()
                ).get_allocator() == std::allocator<std::string>()
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    id_allocator<int>(7)
                ).get_allocator() != id_allocator<int>(8)
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree<int>(
                            std::allocator<int>()
                        ).comp()
                    ),
                    std::less<int>
                >
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    id_allocator<int>(7)
                ).comp().id == 0
            );

            SUCCEED();
        }
 
        TEST_F(btree_test, constructors__input_iter_with_cmp_and_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const int*,
                    const int*
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const std::string*,
                    const std::string*
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const int*,
                    const int*,
                    const std::less<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const int*,
                    const int*,
                    const std::less<int>&,
                    const std::allocator<int>&
                >
            );

            // Single-pass input iterators are accepted.
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::istream_iterator<int>,
                    std::istream_iterator<int>
                >
            );

            // Arguments that aren't iterators are rejected.
            static_assert(
                !std::is_constructible_v<collections::btree<int>, int, int>
            );

            // The deduction guide picks the element type from the iterators.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::begin(distinct_ints),
                            std::end(distinct_ints)
                        )
                    ),
                    collections::btree<int>
                >
            );

            // An empty range gives an empty tree.
            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::begin(distinct_ints)
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::begin(distinct_ints),
                    std::begin(distinct_ints)
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                ).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                ).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                ).maximum()->get() == 8
            );

            // Repeated values are stored once. (At compile time, a leaked
            // node for a rejected duplicate would also fail these.)
            static_assert(
                collections::btree<int>(
                    std::begin(repeated_ints),
                    std::end(repeated_ints)
                ).size() == 3
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::begin(repeated_ints),
                        std::end(repeated_ints)
                    )
                ) == std::vector{1, 2, 3}
            );

            // The comparator passed in decides the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints),
                        std::greater<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            static_assert(
                collections::btree<int, std::greater<int>>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    std::greater<int>()
                ).minimum()->get() == 8
            );

            // The comparator and allocator passed in are the ones stored.
            static_assert(
                collections::btree<int, id_compare>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    id_compare{42}
                ).comp().id == 42
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    id_compare{42},
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                to_vector(
                    collections::btree<int, id_compare, id_allocator<int>>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints),
                        id_compare{42},
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // Elements are constructed from the iterator's value type.
            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words)
                ).size() == 3
            );

            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words)
                ).minimum()->get() == "apple"
            );

            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words)
                ).maximum()->get() == "pear"
            );

            // GCC 14 can't build a `std::vector<std::string>` at compile
            // time, so the full order is checked at runtime.
            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>(
                        std::begin(words),
                        std::end(words)
                    )
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            const auto tree = collections::btree<int>(
                std::istream_iterator<int>(input),
                std::istream_iterator<int>()
            );

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__input_iter_with_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const int*,
                    const int*,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const std::string*,
                    const std::string*,
                    const std::allocator<std::string>&
                >
            );

            // Single-pass input iterators are accepted.
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::istream_iterator<int>,
                    std::istream_iterator<int>,
                    const std::allocator<int>&
                >
            );

            // Arguments that aren't iterators are rejected.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    int,
                    int,
                    const std::allocator<int>&
                >
            );

            // A third argument that is an allocator is deduced as the
            // allocator, not the comparator.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::begin(distinct_ints),
                            std::end(distinct_ints),
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::begin(distinct_ints),
                            std::end(distinct_ints),
                            id_allocator<int>(7)
                        )
                    ),
                    collections::btree<int, std::less<int>, id_allocator<int>>
                >
            );

            // An empty range gives an empty tree.
            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::begin(distinct_ints),
                    std::allocator<int>()
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::begin(distinct_ints),
                    std::begin(distinct_ints),
                    std::allocator<int>()
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    std::allocator<int>()
                ).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints),
                        std::allocator<int>()
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    std::allocator<int>()
                ).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    std::allocator<int>()
                ).maximum()->get() == 8
            );

            // Repeated values are stored once.
            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::begin(repeated_ints),
                        std::end(repeated_ints),
                        std::allocator<int>()
                    )
                ) == std::vector{1, 2, 3}
            );

            // The allocator passed in is the one stored, and it's the one
            // used to build the nodes.
            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    id_allocator<int>(7)
                ).get_allocator() != id_allocator<int>(8)
            );

            static_assert(
                to_vector(
                    collections::btree<int, std::less<int>, id_allocator<int>>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints),
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // The comparator is default-constructed.
            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::begin(distinct_ints),
                    std::end(distinct_ints),
                    id_allocator<int>(7)
                ).comp().id == 0
            );

            // ...but it's still the tree's own `compare_type` that decides
            // the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        std::begin(distinct_ints),
                        std::end(distinct_ints),
                        std::allocator<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            // Elements are constructed from the iterator's value type.
            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words),
                    std::allocator<std::string>()
                ).size() == 3
            );

            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words),
                    std::allocator<std::string>()
                ).minimum()->get() == "apple"
            );

            static_assert(
                collections::btree<std::string>(
                    std::begin(words),
                    std::end(words),
                    std::allocator<std::string>()
                ).maximum()->get() == "pear"
            );

            // GCC 14 can't build a `std::vector<std::string>` at compile
            // time, so the full order is checked at runtime.
            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>(
                        std::begin(words),
                        std::end(words),
                        std::allocator<std::string>()
                    )
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            const auto tree = collections::btree<int>(
                std::istream_iterator<int>(input),
                std::istream_iterator<int>(),
                std::allocator<int>()
            );

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__init_list_with_cmp_and_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::initializer_list<int>
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    std::initializer_list<std::string>
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::initializer_list<int>,
                    const std::less<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::initializer_list<int>,
                    const std::less<int>&,
                    const std::allocator<int>&
                >
            );

            // The constructor isn't `explicit`, so `tree = {...}` works.
            static_assert(
                std::is_convertible_v<
                    std::initializer_list<int>,
                    collections::btree<int>
                >
            );

            // Only the tree's own `compare_type` is accepted.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    std::initializer_list<int>,
                    const std::greater<int>&
                >
            );

            // The deduction guides pick the element type from the list.
            static_assert(
                std::is_same_v<
                    decltype(collections::btree({5, 3, 8, 1, 4})),
                    collections::btree<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            {5, 3, 8, 1, 4},
                            std::greater<int>()
                        )
                    ),
                    collections::btree<int, std::greater<int>>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            {5, 3, 8, 1, 4},
                            std::greater<int>(),
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int, std::greater<int>>
                >
            );

            // An empty list gives an empty tree.
            static_assert(
                collections::btree<int>(std::initializer_list<int>{}).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::initializer_list<int>{}
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>({5, 3, 8, 1, 4}).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>({5, 3, 8, 1, 4})
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>({5, 3, 8, 1, 4}).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>({5, 3, 8, 1, 4}).maximum()->get() == 8
            );

            // Brace initialization picks this constructor.
            static_assert(
                to_vector(
                    collections::btree<int>{5, 3, 8, 1, 4}
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // Repeated values are stored once.
            static_assert(
                collections::btree<int>({2, 1, 2, 3, 1, 3}).size() == 3
            );

            static_assert(
                to_vector(
                    collections::btree<int>({2, 1, 2, 3, 1, 3})
                ) == std::vector{1, 2, 3}
            );

            // The comparator passed in decides the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        {5, 3, 8, 1, 4},
                        std::greater<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            static_assert(
                collections::btree<int, std::greater<int>>(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                ).minimum()->get() == 8
            );

            // The comparator and allocator passed in are the ones stored.
            static_assert(
                collections::btree<int, id_compare>(
                    {5, 3, 8, 1, 4},
                    id_compare{42}
                ).comp().id == 42
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    {5, 3, 8, 1, 4},
                    id_compare{42},
                    id_allocator<int>(7)
                ).comp().id == 42
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    {5, 3, 8, 1, 4},
                    id_compare{42},
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                to_vector(
                    collections::btree<int, id_compare, id_allocator<int>>(
                        {5, 3, 8, 1, 4},
                        id_compare{42},
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // Defaults: a default-constructed comparator and allocator.
            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    {5, 3, 8, 1, 4}
                ).comp().id == 0
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    {5, 3, 8, 1, 4}
                ).get_allocator() == id_allocator<int>()
            );

            // Strings are copied out of the list.
            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>({"pear", "apple", "fig"})
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            // Copy-list-initialization works at runtime too.
            const collections::btree<int> tree = {3, 1, 2, 3};

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__init_list_with_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::initializer_list<int>,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    std::initializer_list<std::string>,
                    const std::allocator<std::string>&
                >
            );

            // A second argument that is an allocator is deduced as the
            // allocator, not the comparator.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            {5, 3, 8, 1, 4},
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            {5, 3, 8, 1, 4},
                            id_allocator<int>(7)
                        )
                    ),
                    collections::btree<int, std::less<int>, id_allocator<int>>
                >
            );

            // An empty list gives an empty tree.
            static_assert(
                collections::btree<int>(
                    std::initializer_list<int>{},
                    std::allocator<int>()
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::initializer_list<int>{},
                    std::allocator<int>()
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>(
                    {5, 3, 8, 1, 4},
                    std::allocator<int>()
                ).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        {5, 3, 8, 1, 4},
                        std::allocator<int>()
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>(
                    {5, 3, 8, 1, 4},
                    std::allocator<int>()
                ).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>(
                    {5, 3, 8, 1, 4},
                    std::allocator<int>()
                ).maximum()->get() == 8
            );

            // Repeated values are stored once.
            static_assert(
                to_vector(
                    collections::btree<int>(
                        {2, 1, 2, 3, 1, 3},
                        std::allocator<int>()
                    )
                ) == std::vector{1, 2, 3}
            );

            // The allocator passed in is the one stored, and it's the one
            // used to build the nodes.
            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    {5, 3, 8, 1, 4},
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    {5, 3, 8, 1, 4},
                    id_allocator<int>(7)
                ).get_allocator() != id_allocator<int>(8)
            );

            static_assert(
                to_vector(
                    collections::btree<int, std::less<int>, id_allocator<int>>(
                        {5, 3, 8, 1, 4},
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // The comparator is default-constructed.
            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    {5, 3, 8, 1, 4},
                    id_allocator<int>(7)
                ).comp().id == 0
            );

            // ...but it's still the tree's own `compare_type` that decides
            // the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        {5, 3, 8, 1, 4},
                        std::allocator<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            // Strings are copied out of the list.
            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>(
                        {"pear", "apple", "fig"},
                        std::allocator<std::string>()
                    )
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            // Works at runtime too.
            const collections::btree<int> tree(
                {3, 1, 2, 3},
                std::allocator<int>()
            );

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__from_range_with_cmp_and_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::vector<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    std::from_range_t,
                    std::vector<std::string>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::vector<int>&,
                    const std::less<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::vector<int>&,
                    const std::less<int>&,
                    const std::allocator<int>&
                >
            );

            // Single-pass input ranges are accepted.
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::ranges::istream_view<int>&
                >
            );

            // Arguments that aren't ranges are rejected.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    int
                >
            );

            // Ranges whose elements don't implicitly convert are rejected.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::vector<std::string>&
                >
            );

            static_assert(
                !std::is_constructible_v<
                    collections::btree<std::string>,
                    std::from_range_t,
                    std::vector<std::string_view>&
                >
            );

            // Copying from a range of move-only elements is rejected.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<std::unique_ptr<int>>,
                    std::from_range_t,
                    std::vector<std::unique_ptr<int>>&
                >
            );

            // The deduction guides pick the element type from the range.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(std::from_range, distinct_ints)
                    ),
                    collections::btree<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::from_range,
                            distinct_ints,
                            std::greater<int>()
                        )
                    ),
                    collections::btree<int, std::greater<int>>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::from_range,
                            distinct_ints,
                            std::greater<int>(),
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int, std::greater<int>>
                >
            );

            // An empty range gives an empty tree.
            static_assert(
                collections::btree<int>(
                    std::from_range,
                    std::views::empty<int>
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::from_range,
                    std::views::empty<int>
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints
                ).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>(std::from_range, distinct_ints)
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints
                ).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints
                ).maximum()->get() == 8
            );

            // Repeated values are stored once.
            static_assert(
                to_vector(
                    collections::btree<int>(std::from_range, repeated_ints)
                ) == std::vector{1, 2, 3}
            );

            // Views and temporary containers both work.
            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        std::views::iota(0, 10) |
                        std::views::filter([](const int x) {
                            return x % 3 == 0;
                        })
                    )
                ) == std::vector{0, 3, 6, 9}
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        std::vector{3, 1, 2}
                    )
                ) == std::vector{1, 2, 3}
            );

            // The comparator passed in decides the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        std::from_range,
                        distinct_ints,
                        std::greater<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            // The comparator and allocator passed in are the ones stored.
            static_assert(
                collections::btree<int, id_compare>(
                    std::from_range,
                    distinct_ints,
                    id_compare{42}
                ).comp().id == 42
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::from_range,
                    distinct_ints,
                    id_compare{42},
                    id_allocator<int>(7)
                ).comp().id == 42
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::from_range,
                    distinct_ints,
                    id_compare{42},
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                to_vector(
                    collections::btree<int, id_compare, id_allocator<int>>(
                        std::from_range,
                        distinct_ints,
                        id_compare{42},
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // Defaults: a default-constructed comparator and allocator.
            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::from_range,
                    distinct_ints
                ).comp().id == 0
            );

            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::from_range,
                    distinct_ints
                ).get_allocator() == id_allocator<int>()
            );

            // Strings are copied out of an lvalue range.
            const std::vector<std::string> strings = {"pear", "apple", "fig"};

            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>(std::from_range, strings)
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_EQ(strings.size(), 3);

            // Elements of an rvalue range are moved, not copied.
            std::vector<std::unique_ptr<int>> pointers;
            pointers.push_back(std::make_unique<int>(1));
            pointers.push_back(std::make_unique<int>(2));

            const auto owners = collections::btree<std::unique_ptr<int>>(
                std::from_range,
                pointers | std::views::as_rvalue
            );

            EXPECT_EQ(owners.size(), 2);
            EXPECT_EQ(pointers[0], nullptr);
            EXPECT_EQ(pointers[1], nullptr);

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            auto numbers = std::views::istream<int>(input);
            const auto tree = collections::btree<int>(
                std::from_range,
                numbers
            );

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__from_range_with_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::vector<int>&,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    std::from_range_t,
                    std::vector<std::string>&,
                    const std::allocator<std::string>&
                >
            );

            // Single-pass input ranges are accepted.
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    std::ranges::istream_view<int>&,
                    const std::allocator<int>&
                >
            );

            // Arguments that aren't ranges are rejected.
            static_assert(
                !std::is_constructible_v<
                    collections::btree<int>,
                    std::from_range_t,
                    int,
                    const std::allocator<int>&
                >
            );

            // A third argument that is an allocator is deduced as the
            // allocator, not the comparator.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::from_range,
                            distinct_ints,
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::from_range,
                            distinct_ints,
                            id_allocator<int>(7)
                        )
                    ),
                    collections::btree<int, std::less<int>, id_allocator<int>>
                >
            );

            // An empty range gives an empty tree.
            static_assert(
                collections::btree<int>(
                    std::from_range,
                    std::views::empty<int>,
                    std::allocator<int>()
                ).empty()
            );

            static_assert(
                !collections::btree<int>(
                    std::from_range,
                    std::views::empty<int>,
                    std::allocator<int>()
                ).minimum().has_value()
            );

            // Every element is inserted, in sorted order.
            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints,
                    std::allocator<int>()
                ).size() == 5
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        distinct_ints,
                        std::allocator<int>()
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints,
                    std::allocator<int>()
                ).minimum()->get() == 1
            );

            static_assert(
                collections::btree<int>(
                    std::from_range,
                    distinct_ints,
                    std::allocator<int>()
                ).maximum()->get() == 8
            );

            // Repeated values are stored once.
            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        repeated_ints,
                        std::allocator<int>()
                    )
                ) == std::vector{1, 2, 3}
            );

            // Views and temporary containers both work.
            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        std::views::iota(0, 10) |
                        std::views::filter([](const int x) {
                            return x % 3 == 0;
                        }),
                        std::allocator<int>()
                    )
                ) == std::vector{0, 3, 6, 9}
            );

            static_assert(
                to_vector(
                    collections::btree<int>(
                        std::from_range,
                        std::vector{3, 1, 2},
                        std::allocator<int>()
                    )
                ) == std::vector{1, 2, 3}
            );

            // The allocator passed in is the one stored, and it's the one
            // used to build the nodes.
            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    std::from_range,
                    distinct_ints,
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    std::from_range,
                    distinct_ints,
                    id_allocator<int>(7)
                ).get_allocator() != id_allocator<int>(8)
            );

            static_assert(
                to_vector(
                    collections::btree<int, std::less<int>, id_allocator<int>>(
                        std::from_range,
                        distinct_ints,
                        id_allocator<int>(7)
                    )
                ) == std::vector{1, 3, 4, 5, 8}
            );

            // The comparator is default-constructed.
            static_assert(
                collections::btree<int, id_compare, id_allocator<int>>(
                    std::from_range,
                    distinct_ints,
                    id_allocator<int>(7)
                ).comp().id == 0
            );

            // ...but it's still the tree's own `compare_type` that decides
            // the order.
            static_assert(
                to_vector(
                    collections::btree<int, std::greater<int>>(
                        std::from_range,
                        distinct_ints,
                        std::allocator<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1}
            );

            // Strings are copied out of an lvalue range.
            const std::vector<std::string> strings = {"pear", "apple", "fig"};

            EXPECT_EQ(
                to_vector(
                    collections::btree<std::string>(
                        std::from_range,
                        strings,
                        std::allocator<std::string>()
                    )
                ),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            // Elements of an rvalue range are moved, not copied.
            std::vector<std::unique_ptr<int>> pointers;
            pointers.push_back(std::make_unique<int>(1));
            pointers.push_back(std::make_unique<int>(2));

            const auto owners = collections::btree<std::unique_ptr<int>>(
                std::from_range,
                pointers | std::views::as_rvalue,
                std::allocator<std::unique_ptr<int>>()
            );

            EXPECT_EQ(owners.size(), 2);
            EXPECT_EQ(pointers[0], nullptr);
            EXPECT_EQ(pointers[1], nullptr);

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            auto numbers = std::views::istream<int>(input);
            const auto tree = collections::btree<int>(
                std::from_range,
                numbers,
                std::allocator<int>()
            );

            EXPECT_EQ(tree.size(), 3);
            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3}));
        }

        TEST_F(btree_test, constructors__copy) {
            static_assert(
                std::is_copy_constructible_v<collections::btree<int>>
            );

            static_assert(
                std::is_copy_constructible_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_copy_constructible_v<
                    collections::btree<int>
                >
            );

            static_assert(
                !std::is_trivially_copy_constructible_v<
                    collections::btree<std::string>
                >
            );
        }

        TEST_F(btree_test, constructors__move) {
            static_assert(
                std::is_move_constructible_v<collections::btree<int>>
            );

            static_assert(
                std::is_move_constructible_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_move_constructible_v<
                    collections::btree<int>
                >
            );

            static_assert(
                !std::is_trivially_move_constructible_v<
                    collections::btree<std::string>
                >
            );
        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(btree_test, destructor) {
            static_assert(std::is_destructible_v<collections::btree<int>>);

            static_assert(
                std::is_destructible_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_destructible_v<collections::btree<int>>
            );

            static_assert(
                !std::is_trivially_destructible_v<
                    collections::btree<std::string>
                >
            );
            
            SUCCEED();
        }

        // ── Operator Tests ──────────────────────────────────────────────────
        
        // ── Methods Tests ───────────────────────────────────────────────────

    } // namespace btree

    // ── iterator Tests ──────────────────────────────────────────────────────
    namespace iterator {
        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(iterator_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                collections::btree<int>::iterator
                >
            );

            static_assert(!collections::btree<int>::iterator().has_value());

            SUCCEED();
        }

        TEST_F(iterator_test, constructors__copy) {
            static_assert(
                std::is_copy_constructible_v<collections::btree<int>>
            );

            SUCCEED();
        }

        TEST_F(iterator_test, constructors__move) {
            static_assert(
                std::is_move_constructible_v<collections::btree<int>>
            );
        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(iterator_test, destructor) {
            static_assert(
                std::is_destructible_v<collections::btree<int>::iterator>
            );

            static_assert(
                std::is_destructible_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    collections::btree<std::string>::iterator
                >
            );

            SUCCEED();
        }

        // ── Operator Tests ──────────────────────────────────────────────────
        TEST_F(iterator_test, operators__copy_assign) {
            static_assert(
                std::is_copy_assignable_v<collections::btree<int>::iterator>
            );

            static_assert(
                std::is_copy_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );


            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );


            SUCCEED();
        }

        TEST_F(iterator_test, operators__move_assign) {
            static_assert(
                std::is_move_assignable_v<collections::btree<int>::iterator>
            );

            static_assert(
                std::is_move_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );


            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );

            SUCCEED();
        } 


        // ── Method Tests ────────────────────────────────────────────────────

    } // namespace iterator

    // ── const_iterator Tests ────────────────────────────────────────────────
    namespace const_iterator {
        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(const_iterator_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                collections::btree<int>::const_iterator
                >
            );

            static_assert(
                !collections::btree<int>::const_iterator().has_value()
            );

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__copy) {
            static_assert(
                std::is_copy_constructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_copy_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );


            static_assert(
                std::is_trivially_copy_constructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__move) {
            static_assert(
                std::is_move_constructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_move_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );
        }

        TEST_F(iterator_test, constructors__btree) {

        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(const_iterator_test, destructor) {
            static_assert(
                std::is_destructible_v<collections::btree<int>::const_iterator>
            );

            static_assert(
                std::is_destructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            SUCCEED();
        }

        // ── Operator Tests ──────────────────────────────────────────────────
        TEST_F(const_iterator_test, operators__copy_assign) {
            static_assert(
                std::is_copy_assignable_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_copy_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );


            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );


            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__move_assign) {
            static_assert(
                std::is_move_assignable_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_move_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<int>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            SUCCEED();
        } 

        // ── Method Tests ────────────────────────────────────────────────────
    } // namespace const_iterator

    // ── node_type Tests ─────────────────────────────────────────────────────
    namespace node_type {
        // ── Constructor Tests ───────────────────────────────────────────────

        // ── Destructor Tests ────────────────────────────────────────────────

        // ── Operator Tests ──────────────────────────────────────────────────
        
        // ── Method Tests ────────────────────────────────────────────────────
    } // namespace node_type
} // namespace collections::btree_testing
