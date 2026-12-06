// ISO C Includes
#include <cstddef>

// ISO C++ Includes
#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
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

        class node_type_test : public ::testing::Test {};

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
        //
        // `Propagate` says whether the allocator follows the elements when a
        // btree is assigned or swapped. By default it doesn't.
        template<typename T, typename Propagate = std::false_type>
        struct id_allocator {
            // ── Aliases ─────────────────────────────────────────────────────────
            using value_type = T;

            using propagate_on_container_copy_assignment = Propagate;

            using propagate_on_container_move_assignment = Propagate;

            using propagate_on_container_swap = Propagate;

            // ── Fields ──────────────────────────────────────────────────────────
            int id;

            // ── Constructors ────────────────────────────────────────────────────
            constexpr id_allocator() noexcept : id(0) {}

            explicit constexpr id_allocator(const int id) noexcept : id(id) {}

            // Needed so the btree can rebind this to its node type and back.
            template<typename U>
            explicit constexpr id_allocator(
                const id_allocator<U, Propagate>& other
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

        // An `id_allocator` that follows the elements when a btree is
        // assigned or swapped.
        template<typename T>
        using propagating_allocator = id_allocator<T, std::true_type>;

        // ── `struct limited_allocator` Definition ───────────────────────────
        // An allocator that reports a fixed `max_size()`, so a test can tell
        // whether a btree asks its allocator for its limit.
        template<typename T, std::size_t Limit>
        struct limited_allocator {
            // ── Aliases ─────────────────────────────────────────────────────
            using value_type = T;

            // Spelled out because `std::allocator_traits` can only rebind
            // allocators whose template parameters are all types.
            template<typename U>
            struct rebind {
                using other = limited_allocator<U, Limit>;
            };

            // ── Constructors ────────────────────────────────────────────────
            constexpr limited_allocator() noexcept = default;

            template<typename U>
            constexpr limited_allocator(
                const limited_allocator<U, Limit>&
            ) noexcept {}

            // ── Operators ───────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto operator==(
                const limited_allocator&
            ) const noexcept -> bool = default;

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

            [[nodiscard]]
            constexpr auto max_size() const noexcept -> std::size_t {
                return Limit;
            }
        };

        // ── `struct counting_allocator` Definition ──────────────────────────
        // An allocator that counts how many of its allocations are still
        // live, so a test can tell whether a btree frees every node it makes.
        template<typename T>
        struct counting_allocator {
            // ── Aliases ─────────────────────────────────────────────────────
            using value_type = T;

            // ── Fields ──────────────────────────────────────────────────────
            int* live;

            // ── Constructors ────────────────────────────────────────────────
            explicit constexpr counting_allocator(int* const live) noexcept
                : live(live) {}

            template<typename U>
            constexpr counting_allocator(
                const counting_allocator<U>& other
            ) noexcept : live(other.live) {}

            // ── Operators ───────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto operator==(
                const counting_allocator&
            ) const noexcept -> bool = default;

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto allocate(const std::size_t n) -> value_type* {
                ++*this->live;
                return std::allocator<value_type>().allocate(n);
            }

            constexpr void deallocate(
                value_type* const p,
                const std::size_t n
            ) noexcept {
                --*this->live;
                std::allocator<value_type>().deallocate(p, n);
            }
        };

        // ── Aliases ─────────────────────────────────────────────────────────
        // A tree of `int`s and its iterator and node types, which the tests
        // for those types use throughout.
        using int_tree = collections::btree<int>;

        using int_iterator = int_tree::iterator;

        using int_const_iterator = int_tree::const_iterator;

        using int_node_type = int_tree::node_type;

        // ── Functions ───────────────────────────────────────────────────────
        // Collects a btree's elements in iteration order.
        template<typename Tree>
        [[nodiscard]]
        constexpr auto to_vector(
            const Tree& tree
        ) -> std::vector<typename Tree::value_type> {
            return {tree.begin(), tree.end()};
        }

        // ── Concepts ────────────────────────────────────────────────────────
        // Whether `insert_range()` accepts a range of type `R`. Spelled out
        // as a concept so a test can check a call that shouldn't compile.
        template<typename Tree, typename R>
        concept can_insert_range = requires(Tree& tree, R&& range) {
            tree.insert_range(std::forward<R>(range));
        };

        // Whether `extract()` can be called on a tree of type `Tree`, which
        // may be `const`.
        template<typename Tree>
        concept can_extract = requires(Tree& tree) {
            tree.extract(tree.cbegin());
        };

        // Whether a tree of type `Tree` can merge in a `Source`, which may
        // be `const` or an rvalue.
        template<typename Tree, typename Source>
        concept can_merge = requires(Tree& tree, Source&& source) {
            tree.merge(std::forward<Source>(source));
        };

        // ── Constants ───────────────────────────────────────────────────────
        // Unsorted input with no repeated values.
        constexpr int distinct_ints[] = {5, 3, 8, 1, 4};

        // Unsorted input where some values repeat.
        constexpr int repeated_ints[] = {2, 1, 2, 3, 1, 3};

        constexpr std::string_view words[] = {"pear", "apple", "fig"};

        // Insertion orders of 1 to 7 that give differently shaped trees: a
        // chain of right children, a chain of left children, a balanced
        // tree, and a zigzag.
        constexpr int shapes[4][7] = {
            {1, 2, 3, 4, 5, 6, 7},
            {7, 6, 5, 4, 3, 2, 1},
            {4, 2, 6, 1, 3, 5, 7},
            {1, 7, 2, 6, 3, 5, 4}
        };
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

            // Copying an empty tree gives an empty tree.
            static_assert([] {
                const collections::btree<int> original;
                const collections::btree<int> copy(original);
                return copy.empty() && !copy.minimum().has_value();
            }());

            // The copy has the same elements, in the same order.
            static_assert([] {
                const collections::btree<int> original{5, 3, 8, 1, 4};
                const collections::btree<int> copy(original);
                return copy.size() == 5 &&
                    to_vector(copy) == std::vector{1, 3, 4, 5, 8} &&
                    copy.minimum()->get() == 1 &&
                    copy.maximum()->get() == 8;
            }());

            // The copy owns its own nodes...
            static_assert([] {
                const collections::btree<int> original{5, 3, 8, 1, 4};
                const collections::btree<int> copy(original);
                return &*copy.begin() != &*original.begin();
            }());

            // ...so changing one doesn't change the other.
            static_assert([] {
                collections::btree<int> original{5, 3, 8};
                collections::btree<int> copy(original);
                static_cast<void>(copy.emplace(1));
                static_cast<void>(original.emplace(9));
                return to_vector(original) == std::vector{3, 5, 8, 9} &&
                    to_vector(copy) == std::vector{1, 3, 5, 8};
            }());

            // The comparator is copied.
            static_assert([] {
                const collections::btree<int, id_compare> original(
                    {5, 3, 8},
                    id_compare{42}
                );
                return collections::btree<int, id_compare>(
                    original
                ).comp().id == 42;
            }());

            static_assert([] {
                const collections::btree<int, std::greater<int>> original(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                );
                return to_vector(
                    collections::btree<int, std::greater<int>>(original)
                ) == std::vector{8, 5, 4, 3, 1};
            }());

            // The allocator is copied (through
            // `select_on_container_copy_construction`).
            static_assert([] {
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > original({5, 3, 8}, id_allocator<int>(7));
                return collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                >(original).get_allocator() == id_allocator<int>(7);
            }());

            // Strings are copied, not moved out of the original.
            const collections::btree<std::string> original{
                "pear",
                "apple",
                "fig"
            };
            const collections::btree<std::string> copy(original);

            EXPECT_EQ(
                to_vector(copy),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_EQ(
                to_vector(original),
                (std::vector<std::string>{"apple", "fig", "pear"})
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

            static_assert(
                std::is_nothrow_move_constructible_v<collections::btree<int>>
            );

            static_assert(
                std::is_nothrow_move_constructible_v<
                    collections::btree<std::string>
                >
            );

            // Moving an empty tree gives an empty tree.
            static_assert([] {
                collections::btree<int> original;
                const collections::btree<int> moved(std::move(original));
                return moved.empty() && original.empty();
            }());

            // The new tree has the elements, and the old one is left empty.
            static_assert([] {
                collections::btree<int> original{5, 3, 8, 1, 4};
                const collections::btree<int> moved(std::move(original));
                return moved.size() == 5 &&
                    to_vector(moved) == std::vector{1, 3, 4, 5, 8} &&
                    moved.minimum()->get() == 1 &&
                    moved.maximum()->get() == 8 &&
                    original.empty() &&
                    original.size() == 0 &&
                    !original.minimum().has_value();
            }());

            // The nodes themselves are taken over, not copied.
            static_assert([] {
                collections::btree<int> original{5, 3, 8, 1, 4};
                const int* const first = &*original.begin();
                const collections::btree<int> moved(std::move(original));
                return &*moved.begin() == first;
            }());

            // The moved-from tree can still be used.
            static_assert([] {
                collections::btree<int> original{5, 3, 8};
                const collections::btree<int> moved(std::move(original));
                static_cast<void>(original.emplace(1));
                return to_vector(original) == std::vector{1} &&
                    to_vector(moved) == std::vector{3, 5, 8};
            }());

            // The comparator and allocator move with the elements.
            static_assert([] {
                collections::btree<int, id_compare, id_allocator<int>> original(
                    {5, 3, 8},
                    id_compare{42},
                    id_allocator<int>(7)
                );
                const collections::btree<
                    int,
                    id_compare,
                    id_allocator<int>
                > moved(std::move(original));
                return moved.comp().id == 42 &&
                    moved.get_allocator() == id_allocator<int>(7);
            }());

            // Move-only elements work.
            collections::btree<std::unique_ptr<int>> pointers;
            static_cast<void>(pointers.emplace(std::make_unique<int>(1)));
            static_cast<void>(pointers.emplace(std::make_unique<int>(2)));

            const collections::btree<std::unique_ptr<int>> moved(
                std::move(pointers)
            );

            EXPECT_EQ(moved.size(), 2);
            EXPECT_TRUE(pointers.empty());
        }

        TEST_F(btree_test, constructors__copy_with_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    const collections::btree<int>&,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    const collections::btree<std::string>&,
                    const std::allocator<std::string>&
                >
            );

            // Deduction uses only the tree, not the allocator argument.
            static_assert(
                std::is_same_v<
                    decltype(
                        collections::btree(
                            std::declval<const collections::btree<int>&>(),
                            std::allocator<int>()
                        )
                    ),
                    collections::btree<int>
                >
            );

            // Copying an empty tree gives an empty tree.
            static_assert([] {
                const collections::btree<int> original;
                return collections::btree<int>(
                    original,
                    std::allocator<int>()
                ).empty();
            }());

            // The copy has the same elements, in the same order, in nodes of
            // its own.
            static_assert([] {
                const collections::btree<int> original{5, 3, 8, 1, 4};
                const collections::btree<int> copy(
                    original,
                    std::allocator<int>()
                );
                return to_vector(copy) == std::vector{1, 3, 4, 5, 8} &&
                    copy.minimum()->get() == 1 &&
                    copy.maximum()->get() == 8 &&
                    &*copy.begin() != &*original.begin() &&
                    to_vector(original) == std::vector{1, 3, 4, 5, 8};
            }());

            // The allocator passed in is used; the comparator is copied.
            static_assert([] {
                const collections::btree<
                    int,
                    id_compare,
                    id_allocator<int>
                > original({5, 3, 8}, id_compare{42}, id_allocator<int>(7));
                const collections::btree<
                    int,
                    id_compare,
                    id_allocator<int>
                > copy(original, id_allocator<int>(8));
                return copy.get_allocator() == id_allocator<int>(8) &&
                    copy.comp().id == 42 &&
                    original.get_allocator() == id_allocator<int>(7) &&
                    to_vector(copy) == std::vector{3, 5, 8};
            }());

            static_assert([] {
                const collections::btree<int, std::greater<int>> original(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                );
                return to_vector(
                    collections::btree<int, std::greater<int>>(
                        original,
                        std::allocator<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1};
            }());

            // Strings are copied, not moved out of the original.
            const collections::btree<std::string> original{
                "pear",
                "apple",
                "fig"
            };
            const collections::btree<std::string> copy(
                original,
                std::allocator<std::string>()
            );

            EXPECT_EQ(
                to_vector(copy),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_EQ(
                to_vector(original),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );
        }

        TEST_F(btree_test, constructors__move_with_alloc) {
            static_assert(
                std::is_constructible_v<
                    collections::btree<int>,
                    collections::btree<int>&&,
                    const std::allocator<int>&
                >
            );

            static_assert(
                std::is_constructible_v<
                    collections::btree<std::string>,
                    collections::btree<std::string>&&,
                    const std::allocator<std::string>&
                >
            );

            // Moving an empty tree gives an empty tree.
            static_assert([] {
                collections::btree<int> original;
                return collections::btree<int>(
                    std::move(original),
                    std::allocator<int>()
                ).empty();
            }());

            // With an equal allocator, the nodes are taken over.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>>
                    original({5, 3, 8, 1, 4}, id_allocator<int>(7));
                const int* const first = &*original.begin();
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > moved(std::move(original), id_allocator<int>(7));
                return to_vector(moved) == std::vector{1, 3, 4, 5, 8} &&
                    moved.minimum()->get() == 1 &&
                    moved.maximum()->get() == 8 &&
                    &*moved.begin() == first &&
                    original.empty();
            }());

            // With a different allocator, the elements go into new nodes
            // from the new allocator.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>>
                    original({5, 3, 8, 1, 4}, id_allocator<int>(7));
                const int* const first = &*original.begin();
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > moved(std::move(original), id_allocator<int>(8));
                return to_vector(moved) == std::vector{1, 3, 4, 5, 8} &&
                    moved.minimum()->get() == 1 &&
                    moved.maximum()->get() == 8 &&
                    moved.get_allocator() == id_allocator<int>(8) &&
                    &*moved.begin() != first &&
                    original.empty();
            }());

            static_assert([] {
                collections::btree<int, id_compare, id_allocator<int>> original(
                    {5, 3, 8},
                    id_compare{42},
                    id_allocator<int>(7)
                );
                return collections::btree<
                    int,
                    id_compare,
                    id_allocator<int>
                >(std::move(original), id_allocator<int>(8)).comp().id == 42;
            }());

            static_assert([] {
                collections::btree<int, std::greater<int>> original(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                );
                return to_vector(
                    collections::btree<int, std::greater<int>>(
                        std::move(original),
                        std::allocator<int>()
                    )
                ) == std::vector{8, 5, 4, 3, 1};
            }());

            collections::btree<std::unique_ptr<int>> same;
            static_cast<void>(same.emplace(std::make_unique<int>(1)));
            static_cast<void>(same.emplace(std::make_unique<int>(2)));

            const collections::btree<std::unique_ptr<int>> from_same(
                std::move(same),
                std::allocator<std::unique_ptr<int>>()
            );

            EXPECT_EQ(from_same.size(), 2);

            using pointer_tree = collections::btree<
                std::unique_ptr<int>,
                std::less<std::unique_ptr<int>>,
                id_allocator<std::unique_ptr<int>>
            >;

            pointer_tree different(id_allocator<std::unique_ptr<int>>(7));
            static_cast<void>(different.emplace(std::make_unique<int>(1)));
            static_cast<void>(different.emplace(std::make_unique<int>(2)));

            const pointer_tree from_different(
                std::move(different),
                id_allocator<std::unique_ptr<int>>(8)
            );

            EXPECT_EQ(from_different.size(), 2);
            EXPECT_TRUE(different.empty());
            EXPECT_EQ(
                from_different.get_allocator(),
                id_allocator<std::unique_ptr<int>>(8)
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

            const auto tree = collections::btree<int>({1, 2, 3, 4, 5});
            EXPECT_NO_THROW(tree.~btree());
            EXPECT_TRUE(tree.empty());
            EXPECT_EQ(tree.size(), 0);
        }

        // ── Operator Tests ──────────────────────────────────────────────────
        TEST_F(btree_test, operators__copy_assign) {
            static_assert(std::is_copy_assignable_v<collections::btree<int>>);

            static_assert(
                std::is_copy_assignable_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_copy_assignable_v<collections::btree<int>>
            );

            static_assert(
                !std::is_trivially_copy_assignable_v<
                    collections::btree<std::string>
                >
            );

            // Assignment returns a reference to the tree assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>() =
                        std::declval<const collections::btree<int>&>()
                    ),
                    collections::btree<int>&
                >
            );

            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int> other{5, 3, 8};
                return &(tree = other) == &tree;
            }());

            // Assigning to an empty tree copies every element.
            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int> other{5, 3, 8, 1, 4};
                tree = other;
                return tree.size() == 5 &&
                    to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8;
            }());

            // The old elements are replaced, not merged with the new ones.
            // (At compile time, a leaked old node would also fail this.)
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                const collections::btree<int> other{5, 3, 8};
                tree = other;
                return tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Assigning an empty tree empties the tree.
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                const collections::btree<int> other;
                tree = other;
                return tree.empty() &&
                    tree.size() == 0 &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value();
            }());

            // The tree gets nodes of its own...
            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int> other{5, 3, 8};
                tree = other;
                return &*tree.begin() != &*other.begin();
            }());

            // ...so changing one doesn't change the other.
            static_assert([] {
                collections::btree<int> tree;
                collections::btree<int> other{5, 3, 8};
                tree = other;
                static_cast<void>(tree.emplace(1));
                static_cast<void>(other.emplace(9));
                return to_vector(tree) == std::vector{1, 3, 5, 8} &&
                    to_vector(other) == std::vector{3, 5, 8, 9};
            }());

            // Assigning a tree to itself leaves it unchanged.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int>& self = tree;
                tree = self;
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Assignments can be chained.
            static_assert([] {
                collections::btree<int> first;
                collections::btree<int> second;
                const collections::btree<int> third{5, 3, 8};
                first = second = third;
                return to_vector(first) == std::vector{3, 5, 8} &&
                    to_vector(second) == std::vector{3, 5, 8};
            }());

            // The comparator is copied.
            static_assert([] {
                collections::btree<int, id_compare> tree({1, 2}, id_compare{1});
                const collections::btree<int, id_compare> other(
                    {5, 3, 8},
                    id_compare{42}
                );
                tree = other;
                return tree.comp().id == 42;
            }());

            // An allocator that doesn't propagate stays with the tree, and
            // it's the one that builds the new nodes.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>> tree(
                    {1, 2},
                    id_allocator<int>(7)
                );
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > other({5, 3, 8}, id_allocator<int>(8));
                tree = other;
                return tree.get_allocator() == id_allocator<int>(7) &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // An allocator that propagates is copied along with the
            // elements.
            static_assert([] {
                collections::btree<
                    int,
                    std::less<int>,
                    propagating_allocator<int>
                > tree({1, 2}, propagating_allocator<int>(7));
                const collections::btree<
                    int,
                    std::less<int>,
                    propagating_allocator<int>
                > other({5, 3, 8}, propagating_allocator<int>(8));
                tree = other;
                return tree.get_allocator() == propagating_allocator<int>(8) &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // Strings are copied, not moved out of the other tree.
            collections::btree<std::string> tree{"kiwi"};
            const collections::btree<std::string> other{"pear", "apple", "fig"};
            tree = other;

            EXPECT_EQ(
                to_vector(tree),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_EQ(
                to_vector(other),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );
        }

        TEST_F(btree_test, operators__move_assign) {
            static_assert(std::is_move_assignable_v<collections::btree<int>>);

            static_assert(
                std::is_move_assignable_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_move_assignable_v<collections::btree<int>>
            );

            static_assert(
                !std::is_trivially_move_assignable_v<
                    collections::btree<std::string>
                >
            );

            // `noexcept` when any two allocators are always equal...
            static_assert(
                std::is_nothrow_move_assignable_v<collections::btree<int>>
            );

            static_assert(
                std::is_nothrow_move_assignable_v<
                    collections::btree<std::string>
                >
            );

            // ...but not when unequal allocators force elements to be moved
            // one at a time.
            static_assert(
                !std::is_nothrow_move_assignable_v<
                    collections::btree<int, std::less<int>, id_allocator<int>>
                >
            );

            // Assignment returns a reference to the tree assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>() =
                        std::declval<collections::btree<int>&&>()
                    ),
                    collections::btree<int>&
                >
            );

            static_assert([] {
                collections::btree<int> tree;
                collections::btree<int> other{5, 3, 8};
                return &(tree = std::move(other)) == &tree;
            }());

            // The tree gets the elements, and the other one is left empty.
            static_assert([] {
                collections::btree<int> tree;
                collections::btree<int> other{5, 3, 8, 1, 4};
                tree = std::move(other);
                return tree.size() == 5 &&
                    to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8 &&
                    other.empty() &&
                    other.size() == 0 &&
                    !other.minimum().has_value();
            }());

            // The old elements are freed and replaced. (At compile time, a
            // leaked old node would also fail this.)
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                collections::btree<int> other{5, 3, 8};
                tree = std::move(other);
                return tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Assigning an empty tree empties the tree.
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                collections::btree<int> other;
                tree = std::move(other);
                return tree.empty() && !tree.minimum().has_value();
            }());

            // The nodes themselves are taken over, not copied.
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                collections::btree<int> other{5, 3, 8};
                const int* const first = &*other.begin();
                tree = std::move(other);
                return &*tree.begin() == first;
            }());

            // The moved-from tree can still be used.
            static_assert([] {
                collections::btree<int> tree;
                collections::btree<int> other{5, 3, 8};
                tree = std::move(other);
                static_cast<void>(other.emplace(1));
                return to_vector(other) == std::vector{1} &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // Moving a tree into itself leaves it unchanged. (The standard
            // doesn't require this, but this implementation checks for it.)
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                collections::btree<int>& self = tree;
                tree = std::move(self);
                return to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The comparator moves with the elements.
            static_assert([] {
                collections::btree<int, id_compare> tree({1, 2}, id_compare{1});
                collections::btree<int, id_compare> other(
                    {5, 3, 8},
                    id_compare{42}
                );
                tree = std::move(other);
                return tree.comp().id == 42;
            }());

            // With an equal allocator that doesn't propagate, the nodes are
            // taken over.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>> tree(
                    {1, 2},
                    id_allocator<int>(7)
                );
                collections::btree<int, std::less<int>, id_allocator<int>>
                    other({5, 3, 8}, id_allocator<int>(7));
                const int* const first = &*other.begin();
                tree = std::move(other);
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    &*tree.begin() == first &&
                    tree.get_allocator() == id_allocator<int>(7) &&
                    other.empty();
            }());

            // With a different allocator that doesn't propagate, the tree
            // keeps its own allocator and moves the elements into new nodes.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>> tree(
                    {1, 2},
                    id_allocator<int>(7)
                );
                collections::btree<int, std::less<int>, id_allocator<int>>
                    other({5, 3, 8}, id_allocator<int>(8));
                const int* const first = &*other.begin();
                tree = std::move(other);
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8 &&
                    &*tree.begin() != first &&
                    tree.get_allocator() == id_allocator<int>(7) &&
                    other.empty();
            }());

            // An allocator that propagates comes along, so the nodes are
            // taken over even when the allocators differ.
            static_assert([] {
                collections::btree<
                    int,
                    std::less<int>,
                    propagating_allocator<int>
                > tree({1, 2}, propagating_allocator<int>(7));
                collections::btree<
                    int,
                    std::less<int>,
                    propagating_allocator<int>
                > other({5, 3, 8}, propagating_allocator<int>(8));
                const int* const first = &*other.begin();
                tree = std::move(other);
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    &*tree.begin() == first &&
                    tree.get_allocator() == propagating_allocator<int>(8) &&
                    other.empty();
            }());

            // Move-only elements work with an equal allocator...
            collections::btree<std::unique_ptr<int>> same;
            static_cast<void>(same.emplace(std::make_unique<int>(1)));
            static_cast<void>(same.emplace(std::make_unique<int>(2)));

            collections::btree<std::unique_ptr<int>> to_same;
            static_cast<void>(to_same.emplace(std::make_unique<int>(3)));
            to_same = std::move(same);

            EXPECT_EQ(to_same.size(), 2);
            EXPECT_TRUE(same.empty());

            // ...and with a different one, where each element is moved.
            using pointer_tree = collections::btree<
                std::unique_ptr<int>,
                std::less<std::unique_ptr<int>>,
                id_allocator<std::unique_ptr<int>>
            >;

            pointer_tree different(id_allocator<std::unique_ptr<int>>(8));
            static_cast<void>(different.emplace(std::make_unique<int>(1)));
            static_cast<void>(different.emplace(std::make_unique<int>(2)));

            pointer_tree to_different(id_allocator<std::unique_ptr<int>>(7));
            static_cast<void>(to_different.emplace(std::make_unique<int>(3)));
            to_different = std::move(different);

            EXPECT_EQ(to_different.size(), 2);
            EXPECT_TRUE(different.empty());
            EXPECT_EQ(
                to_different.get_allocator(),
                id_allocator<std::unique_ptr<int>>(7)
            );

            // Strings are moved, not copied.
            collections::btree<std::string> tree{"kiwi"};
            collections::btree<std::string> other{"pear", "apple", "fig"};
            tree = std::move(other);

            EXPECT_EQ(
                to_vector(tree),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_TRUE(other.empty());
        }

        TEST_F(btree_test, operators__init_list_assign) {
            static_assert(
                std::is_assignable_v<
                    collections::btree<int>&,
                    std::initializer_list<int>
                >
            );

            static_assert(
                std::is_assignable_v<
                    collections::btree<std::string>&,
                    std::initializer_list<std::string>
                >
            );

            // Only lists of the tree's own element type are accepted.
            static_assert(
                !std::is_assignable_v<
                    collections::btree<int>&,
                    std::initializer_list<std::string>
                >
            );

            // Assignment returns a reference to the tree assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>() =
                        std::declval<std::initializer_list<int>>()
                    ),
                    collections::btree<int>&
                >
            );

            static_assert([] {
                collections::btree<int> tree;
                return &(tree = {5, 3, 8}) == &tree;
            }());

            // Assigning to an empty tree inserts every element, in sorted
            // order.
            static_assert([] {
                collections::btree<int> tree;
                tree = {5, 3, 8, 1, 4};
                return tree.size() == 5 &&
                    to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8;
            }());

            // The old elements are replaced, not merged with the new ones.
            // (At compile time, a leaked old node would also fail this.)
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                tree = {5, 3, 8};
                return tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Values the tree already holds are kept once, not doubled.
            static_assert([] {
                collections::btree<int> tree{3, 5};
                tree = {5, 3, 8};
                return tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // Repeated values in the list are stored once.
            static_assert([] {
                collections::btree<int> tree;
                tree = {2, 1, 2, 3, 1, 3};
                return tree.size() == 3 &&
                    to_vector(tree) == std::vector{1, 2, 3};
            }());

            // Assigning an empty list empties the tree.
            static_assert([] {
                collections::btree<int> tree{1, 2, 9};
                tree = {};
                return tree.empty() &&
                    tree.size() == 0 &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value();
            }());

            // The tree can be assigned to again and again.
            static_assert([] {
                collections::btree<int> tree;
                tree = {1, 2, 3};
                tree = {4};
                tree = {7, 6, 5};
                return to_vector(tree) == std::vector{5, 6, 7};
            }());

            // The tree keeps its comparator, and it decides the order.
            static_assert([] {
                collections::btree<int, id_compare> tree({1, 2}, id_compare{42});
                tree = {5, 3, 8};
                return tree.comp().id == 42 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {1, 2},
                    std::greater<int>()
                );
                tree = {5, 3, 8, 1, 4};
                return to_vector(tree) == std::vector{8, 5, 4, 3, 1} &&
                    tree.minimum()->get() == 8 &&
                    tree.maximum()->get() == 1;
            }());

            // The tree keeps its allocator, and it's the one that builds the
            // new nodes.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>> tree(
                    {1, 2},
                    id_allocator<int>(7)
                );
                tree = {5, 3, 8};
                return tree.get_allocator() == id_allocator<int>(7) &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            static_assert([] {
                collections::btree<
                    int,
                    std::less<int>,
                    propagating_allocator<int>
                > tree({1, 2}, propagating_allocator<int>(7));
                tree = {5, 3, 8};
                return tree.get_allocator() == propagating_allocator<int>(7) &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // Strings are copied out of the list.
            collections::btree<std::string> tree{"kiwi"};
            tree = {"pear", "apple", "fig"};

            EXPECT_EQ(
                to_vector(tree),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            EXPECT_EQ(tree.size(), 3);
        }

        // ── Methods Tests ───────────────────────────────────────────────────
        TEST_F(btree_test, methods__get_allocator) {
            // It returns a copy of the tree's `allocator_type`, even though
            // the tree stores the allocator rebound to its node type.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const collections::btree<int>&>()
                            .get_allocator()
                    ),
                    std::allocator<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const collections::btree<std::string>&>()
                            .get_allocator()
                    ),
                    std::allocator<std::string>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<
                            const collections::btree<
                                int,
                                std::less<int>,
                                id_allocator<int>
                            >&
                        >().get_allocator()
                    ),
                    id_allocator<int>
                >
            );

            // It never throws.
            static_assert(
                noexcept(
                    std::declval<const collections::btree<int>&>()
                        .get_allocator()
                )
            );

            static_assert(
                noexcept(
                    std::declval<
                        const collections::btree<
                            int,
                            std::less<int>,
                            id_allocator<int>
                        >&
                    >().get_allocator()
                )
            );

            // A default-constructed tree has a default-constructed
            // allocator.
            static_assert(
                collections::btree<int>().get_allocator() ==
                std::allocator<int>()
            );

            static_assert(
                collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                >().get_allocator() == id_allocator<int>()
            );

            // It returns the allocator the tree was built with...
            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    std::less<int>(),
                    id_allocator<int>(7)
                ).get_allocator() == id_allocator<int>(7)
            );

            // ...and not some other one.
            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    id_allocator<int>(7)
                ).get_allocator() != id_allocator<int>(8)
            );

            // It works on a const tree.
            static_assert([] {
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > tree({5, 3, 8}, id_allocator<int>(7));
                return tree.get_allocator() == id_allocator<int>(7);
            }());

            // Adding and removing elements doesn't change the allocator.
            static_assert([] {
                collections::btree<int, std::less<int>, id_allocator<int>> tree(
                    id_allocator<int>(7)
                );
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                const bool after_emplace =
                    tree.get_allocator() == id_allocator<int>(7);
                tree.clear();
                return after_emplace &&
                    tree.get_allocator() == id_allocator<int>(7);
            }());

            // Calling it more than once gives the same allocator each time.
            static_assert([] {
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > tree({5, 3, 8}, id_allocator<int>(7));
                return tree.get_allocator() == tree.get_allocator();
            }());

            // The result is a copy: changing it doesn't change the tree's.
            static_assert([] {
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > tree({5, 3, 8}, id_allocator<int>(7));
                id_allocator<int> copy = tree.get_allocator();
                copy.id = 9;
                return copy == id_allocator<int>(9) &&
                    tree.get_allocator() == id_allocator<int>(7);
            }());

            // The result can allocate memory of its own.
            static_assert([] {
                const collections::btree<
                    int,
                    std::less<int>,
                    id_allocator<int>
                > tree({5, 3, 8}, id_allocator<int>(7));
                id_allocator<int> allocator = tree.get_allocator();
                int* const memory = allocator.allocate(3);
                std::construct_at(memory, 42);
                const bool stored = *memory == 42;
                std::destroy_at(memory);
                allocator.deallocate(memory, 3);
                return stored;
            }());

            // Strings work too.
            const collections::btree<
                std::string,
                std::less<std::string>,
                id_allocator<std::string>
            > words({"pear", "apple", "fig"}, id_allocator<std::string>(7));

            EXPECT_EQ(words.get_allocator(), id_allocator<std::string>(7));
            EXPECT_EQ(words.size(), 3);
        }

        TEST_F(btree_test, methods__size) {
            // It returns the tree's `size_type`, never throws, and works on a
            // const tree.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const collections::btree<int>&>().size()
                    ),
                    collections::btree<int>::size_type
                >
            );

            static_assert(
                std::is_same_v<
                    collections::btree<int>::size_type,
                    std::size_t
                >
            );

            static_assert(
                noexcept(std::declval<const collections::btree<int>&>().size())
            );

            // An empty tree has size 0.
            static_assert(collections::btree<int>().size() == 0);

            static_assert(collections::btree<std::string>().size() == 0);

            // Each new value adds one...
            static_assert([] {
                collections::btree<int> tree;
                bool counted = true;
                int expected = 0;
                for (const int value : {5, 3, 8, 1, 4}) {
                    static_cast<void>(tree.emplace(value));
                    ++expected;
                    counted = counted &&
                        tree.size() == static_cast<std::size_t>(expected);
                }
                return counted;
            }());

            // ...but a value the tree already holds doesn't.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                static_cast<void>(tree.emplace(8));
                return tree.size() == 3;
            }());

            static_assert(
                collections::btree<int>({2, 1, 2, 3, 1, 3}).size() == 3
            );

            // It matches the number of elements iteration visits.
            static_assert([] {
                const collections::btree<int> tree{5, 3, 8, 1, 4, 9, 2};
                return tree.size() ==
                    static_cast<std::size_t>(
                        std::distance(tree.begin(), tree.end())
                    );
            }());

            // It agrees with `empty()`.
            static_assert([] {
                collections::btree<int> tree;
                const bool empty_at_start = tree.empty() && tree.size() == 0;
                static_cast<void>(tree.emplace(1));
                return empty_at_start && !tree.empty() && tree.size() == 1;
            }());

            // Clearing the tree sets it back to 0, and it counts up again
            // afterwards.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                tree.clear();
                const bool cleared = tree.size() == 0;
                static_cast<void>(tree.emplace(7));
                return cleared && tree.size() == 1;
            }());

            // Copies have the same size; moves carry the size over and leave
            // 0 behind.
            static_assert([] {
                collections::btree<int> original{5, 3, 8, 1, 4};
                const collections::btree<int> copy(original);
                const collections::btree<int> moved(std::move(original));
                return copy.size() == 5 &&
                    moved.size() == 5 &&
                    original.size() == 0;
            }());

            // Assignment replaces the size rather than adding to it.
            static_assert([] {
                collections::btree<int> tree{1, 2, 9, 10};
                const collections::btree<int> other{5, 3, 8};
                tree = other;
                const bool after_copy = tree.size() == 3;
                tree = {7};
                return after_copy && tree.size() == 1;
            }());

            // The comparator decides which values count as the same.
            static_assert(
                collections::btree<int, std::greater<int>>(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                ).size() == 5
            );

            // A larger tree counts every element.
            static_assert([] {
                collections::btree<int> tree;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once, in a scrambled order.
                    static_cast<void>(tree.emplace((i * 37) % 100));
                }
                return tree.size() == 100;
            }());

            // It never goes past `max_size()`.
            static_assert([] {
                const collections::btree<int> tree{5, 3, 8};
                return tree.size() <= tree.max_size();
            }());

            // Strings are counted the same way.
            collections::btree<std::string> words{"pear", "apple", "fig"};

            EXPECT_EQ(words.size(), 3);

            static_cast<void>(words.emplace("apple"));
            EXPECT_EQ(words.size(), 3);

            static_cast<void>(words.emplace("kiwi"));
            EXPECT_EQ(words.size(), 4);

            words.clear();
            EXPECT_EQ(words.size(), 0);
        }

        TEST_F(btree_test, methods__max_size) {
            // It returns the tree's `size_type`, never throws, and works on a
            // const tree.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const collections::btree<int>&>()
                            .max_size()
                    ),
                    collections::btree<int>::size_type
                >
            );

            static_assert(
                noexcept(
                    std::declval<const collections::btree<int>&>().max_size()
                )
            );

            // It's large...
            static_assert(collections::btree<int>().max_size() > 1'000'000);

            // ...but never more than `difference_type` can count, so the
            // distance between any two iterators fits.
            static_assert(
                collections::btree<int>().max_size() <=
                static_cast<std::size_t>(
                    std::numeric_limits<std::ptrdiff_t>::max()
                )
            );

            // Each element takes a whole node (the value plus three
            // pointers), so the limit is lower than for bare values.
            static_assert(
                collections::btree<int>().max_size() <=
                std::numeric_limits<std::size_t>::max() /
                    (sizeof(int) + 3 * sizeof(void*))
            );

            static_assert(
                collections::btree<int>().max_size() <
                std::allocator_traits<std::allocator<int>>::max_size(
                    std::allocator<int>()
                )
            );

            // Bigger elements mean bigger nodes, so fewer of them fit.
            static_assert(
                collections::btree<std::array<char, 1000>>().max_size() <
                collections::btree<int>().max_size()
            );

            static_assert(
                collections::btree<std::string>().max_size() <
                collections::btree<int>().max_size()
            );

            // It's the allocator's limit when that's the smaller one...
            static_assert(
                collections::btree<
                    int,
                    std::less<int>,
                    limited_allocator<int, 10>
                >().max_size() == 10
            );

            static_assert(
                collections::btree<
                    int,
                    std::less<int>,
                    limited_allocator<int, 0>
                >().max_size() == 0
            );

            // ...and `difference_type`'s limit when the allocator's is
            // larger.
            static_assert(
                collections::btree<
                    int,
                    std::less<int>,
                    limited_allocator<
                        int,
                        std::numeric_limits<std::size_t>::max()
                    >
                >().max_size() ==
                static_cast<std::size_t>(
                    std::numeric_limits<std::ptrdiff_t>::max()
                )
            );

            // It doesn't depend on what the tree holds.
            static_assert([] {
                collections::btree<int> tree;
                const std::size_t empty_limit = tree.max_size();
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                const std::size_t filled_limit = tree.max_size();
                tree.clear();
                return empty_limit == filled_limit &&
                    tree.max_size() == empty_limit;
            }());

            // Every tree of the same type has the same limit.
            static_assert(
                collections::btree<int>({5, 3, 8, 1, 4}).max_size() ==
                collections::btree<int>().max_size()
            );

            static_assert(
                collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                ).max_size() ==
                collections::btree<int>().max_size()
            );

            // The tree's size never goes past it.
            static_assert([] {
                const collections::btree<int> tree{5, 3, 8, 1, 4};
                return tree.size() <= tree.max_size();
            }());

            // It works at runtime too.
            const collections::btree<std::string> words{"pear", "apple"};

            EXPECT_GT(words.max_size(), words.size());
            EXPECT_EQ(
                words.max_size(),
                collections::btree<std::string>().max_size()
            );
        }

        TEST_F(btree_test, methods__empty) {
            // It returns `bool`, never throws, and works on a const tree.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const collections::btree<int>&>().empty()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const collections::btree<int>&>().empty()
                )
            );

            // Trees built with nothing in them are empty.
            static_assert(collections::btree<int>().empty());

            static_assert(collections::btree<std::string>().empty());

            static_assert(
                collections::btree<int>(std::initializer_list<int>{}).empty()
            );

            static_assert(
                collections::btree<int>(
                    std::from_range,
                    std::views::empty<int>
                ).empty()
            );

            // Trees built with something in them aren't.
            static_assert(!collections::btree<int>{5}.empty());

            static_assert(!collections::btree<int>{5, 3, 8, 1, 4}.empty());

            // One element is enough to make a tree non-empty...
            static_assert([] {
                collections::btree<int> tree;
                const bool empty_before = tree.empty();
                static_cast<void>(tree.emplace(5));
                return empty_before && !tree.empty();
            }());

            // ...and adding a value it already holds keeps it non-empty.
            static_assert([] {
                collections::btree<int> tree{5};
                static_cast<void>(tree.emplace(5));
                return !tree.empty();
            }());

            // Clearing a tree empties it, and it can be filled again.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                tree.clear();
                const bool cleared = tree.empty();
                static_cast<void>(tree.emplace(7));
                return cleared && !tree.empty();
            }());

            // Clearing an empty tree leaves it empty.
            static_assert([] {
                collections::btree<int> tree;
                tree.clear();
                return tree.empty();
            }());

            // It agrees with `size()` and with iteration.
            static_assert([] {
                collections::btree<int> tree;
                const bool agrees_when_empty =
                    tree.empty() == (tree.size() == 0) &&
                    tree.empty() == (tree.begin() == tree.end());
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                return agrees_when_empty &&
                    tree.empty() == (tree.size() == 0) &&
                    tree.empty() == (tree.begin() == tree.end());
            }());

            // A copy is empty exactly when the original is.
            static_assert([] {
                const collections::btree<int> empty_original;
                const collections::btree<int> full_original{5, 3, 8};
                const collections::btree<int> empty_copy(empty_original);
                const collections::btree<int> full_copy(full_original);
                return empty_copy.empty() && !full_copy.empty();
            }());

            // Moving takes the elements, leaving the moved-from tree empty.
            static_assert([] {
                collections::btree<int> original{5, 3, 8};
                const collections::btree<int> moved(std::move(original));
                return !moved.empty() && original.empty();
            }());

            // Assigning an empty tree or an empty list empties a tree.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int> nothing;
                tree = nothing;
                const bool after_copy = tree.empty();
                tree = {1, 2};
                const bool refilled = !tree.empty();
                tree = {};
                return after_copy && refilled && tree.empty();
            }());

            // The comparator and allocator don't affect it.
            static_assert(
                collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                ).empty()
            );

            static_assert(
                !collections::btree<int, std::greater<int>>(
                    {5, 3, 8},
                    std::greater<int>()
                ).empty()
            );

            static_assert(
                collections::btree<int, std::less<int>, id_allocator<int>>(
                    id_allocator<int>(7)
                ).empty()
            );

            // Strings work the same way.
            collections::btree<std::string> words;
            EXPECT_TRUE(words.empty());

            static_cast<void>(words.emplace("pear"));
            EXPECT_FALSE(words.empty());

            words.clear();
            EXPECT_TRUE(words.empty());
        }

        TEST_F(btree_test, methods__emplace) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // It returns the position of the element and whether it was
            // inserted. It can throw, since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().emplace(1)
                    ),
                    std::pair<collections::btree<int>::iterator, bool>
                >
            );

            static_assert(
                !noexcept(std::declval<collections::btree<int>&>().emplace(1))
            );

            // A new value is inserted, and the iterator points at it.
            static_assert([] {
                collections::btree<int> tree;
                const auto [position, inserted] = tree.emplace(5);
                return inserted &&
                    position != tree.end() &&
                    *position == 5 &&
                    tree.size() == 1 &&
                    to_vector(tree) == std::vector{5};
            }());

            // Each returned iterator points at its own value, in place in
            // the tree.
            static_assert([] {
                collections::btree<int> tree{1, 3, 8};
                const auto [position, inserted] = tree.emplace(5);
                return inserted &&
                    *position == 5 &&
                    *std::prev(position) == 3 &&
                    *std::next(position) == 8 &&
                    position == std::next(tree.begin(), 2);
            }());

            // A value the tree already holds isn't inserted again. The
            // iterator points at the element that was already there. (At
            // compile time, a leaked node for the rejected value would also
            // fail this.)
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const existing = &*std::next(tree.begin());
                const auto [position, inserted] = tree.emplace(5);
                return !inserted &&
                    &*position == existing &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The element already there is kept, not replaced.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                static_cast<void>(tree.emplace(1, 10));
                const auto [position, inserted] = tree.emplace(1, 20);
                return !inserted &&
                    position->second == 10 &&
                    tree.size() == 1;
            }());

            // New minimums and maximums are tracked; values in between
            // leave them alone.
            static_assert([] {
                collections::btree<int> tree{5};
                static_cast<void>(tree.emplace(3));
                const bool new_min = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 5;
                static_cast<void>(tree.emplace(8));
                const bool new_max = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
                static_cast<void>(tree.emplace(4));
                return new_min &&
                    new_max &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Many values in a scrambled order come out sorted.
            static_assert([] {
                collections::btree<int> tree;
                bool every_iterator_right = true;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once.
                    const int value = (i * 37) % 100;
                    const auto [position, inserted] = tree.emplace(value);
                    every_iterator_right = every_iterator_right &&
                        inserted &&
                        *position == value;
                }
                std::vector<int> expected;
                for (int i = 0; i < 100; ++i) {
                    expected.push_back(i);
                }
                return every_iterator_right &&
                    tree.size() == 100 &&
                    to_vector(tree) == expected;
            }());

            // The tree's comparator decides the order and what counts as the
            // same value.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                static_cast<void>(tree.emplace(8));
                const auto [position, inserted] = tree.emplace(3);
                return !inserted &&
                    *position == 3 &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // The element is built in place from the arguments...
            static_assert([] {
                collections::btree<std::pair<int, int>> tree;
                const auto [position, inserted] = tree.emplace(1, 2);
                return inserted &&
                    position->first == 1 &&
                    position->second == 2;
            }());

            static_assert([] {
                collections::btree<std::string> tree;
                const auto [position, inserted] = tree.emplace(3, 'x');
                return inserted && *position == "xxx";
            }());

            // ...or default-constructed when there aren't any.
            static_assert([] {
                collections::btree<int> tree;
                const auto [position, inserted] = tree.emplace();
                return inserted && *position == 0;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    static_cast<void>(tree.emplace(5));
                    static_cast<void>(tree.emplace(3));
                    const bool two = live == 2;
                    static_cast<void>(tree.emplace(5));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Lvalues are copied, rvalues are moved.
            std::string word = "pear";
            collections::btree<std::string> words;
            static_cast<void>(words.emplace(word));

            EXPECT_EQ(word, "pear");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            auto pointer = std::make_unique<int>(7);
            int* const address = pointer.get();
            const auto [position, inserted] =
                pointers.emplace(std::move(pointer));

            EXPECT_TRUE(inserted);
            EXPECT_EQ(pointer, nullptr);
            EXPECT_EQ(position->get(), address);

            // If the element's constructor throws, the tree is left as it
            // was and the node's memory is given back.
            struct picky {
                int value;

                explicit picky(const int value) : value(value) {
                    if (value < 0) {
                        throw std::invalid_argument("negative");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                static_cast<void>(tree.emplace(1));
                static_cast<void>(tree.emplace(2));

                EXPECT_THROW(
                    static_cast<void>(tree.emplace(-1)),
                    std::invalid_argument
                );
                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.minimum()->get().value, 1);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                static_cast<void>(tree.emplace(8));

                armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.emplace(4)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(tree.size(), 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));
                EXPECT_EQ(tree.minimum()->get(), 3);
                EXPECT_EQ(tree.maximum()->get(), 8);

                // The tree still works afterwards.
                EXPECT_TRUE(tree.emplace(4).second);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__emplace_hint) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It returns only the position of the element, unlike
            // emplace(). It can throw, since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().emplace_hint(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >(),
                            1
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                !noexcept(
                    std::declval<collections::btree<int>&>().emplace_hint(
                        std::declval<
                            collections::btree<int>::const_iterator
                        >(),
                        1
                    )
                )
            );

            // An empty tree takes the value with an end() hint.
            static_assert([] {
                collections::btree<int> tree;
                const auto position = tree.emplace_hint(tree.cend(), 5);
                return position == tree.begin() &&
                    *position == 5 &&
                    tree.size() == 1 &&
                    tree.minimum()->get() == 5 &&
                    tree.maximum()->get() == 5;
            }());

            // A value that belongs right before the hint is inserted there.
            // 4 goes before 5, which has no left child; 6 goes before 8,
            // which has a left child (5), so 6 hangs off 5 instead.
            static_assert([] {
                collections::btree<int> tree{5, 8, 3};
                const auto four =
                    tree.emplace_hint(std::next(tree.cbegin()), 4);
                const auto six =
                    tree.emplace_hint(std::next(tree.cbegin(), 3), 6);
                return *four == 4 &&
                    *std::prev(four) == 3 &&
                    *std::next(four) == 5 &&
                    *six == 6 &&
                    *std::prev(six) == 5 &&
                    *std::next(six) == 8 &&
                    to_vector(tree) == std::vector{3, 4, 5, 6, 8};
            }());

            // A value that belongs right after the hint is inserted there.
            // 4 goes after 3, which has no right child; 6 goes after 5,
            // which has a right child (8), so 6 hangs off 8 instead.
            static_assert([] {
                collections::btree<int> tree{3, 5, 8};
                const auto four = tree.emplace_hint(tree.cbegin(), 4);
                const auto six =
                    tree.emplace_hint(std::next(tree.cbegin(), 2), 6);
                return *four == 4 &&
                    *std::prev(four) == 3 &&
                    *std::next(four) == 5 &&
                    *six == 6 &&
                    *std::prev(six) == 5 &&
                    *std::next(six) == 8 &&
                    to_vector(tree) == std::vector{3, 4, 5, 6, 8};
            }());

            // New minimums and maximums are tracked when the hint is right.
            static_assert([] {
                collections::btree<int> tree{5};
                const auto low = tree.emplace_hint(tree.cbegin(), 3);
                const bool new_min = low == tree.begin() &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 5;
                const auto high = tree.emplace_hint(tree.cend(), 8);
                return new_min &&
                    high == std::prev(tree.end()) &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // A value the tree already holds isn't inserted again, whether
            // it's at the hint, next to it, or somewhere else. The iterator
            // points at the element that was already there. (At compile
            // time, a leaked node for the rejected value would also fail
            // this.)
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto five = std::next(tree.cbegin());
                const int* const existing = &*five;
                const auto at_hint = tree.emplace_hint(five, 5);
                const auto next_to_hint =
                    tree.emplace_hint(std::next(five), 5);
                const auto far_away = tree.emplace_hint(tree.cend(), 3);
                return &*at_hint == existing &&
                    &*next_to_hint == existing &&
                    *far_away == 3 &&
                    far_away == tree.begin() &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The element already there is kept, not replaced.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                static_cast<void>(tree.emplace(1, 10));
                const auto position = tree.emplace_hint(tree.cbegin(), 1, 20);
                return position == tree.begin() &&
                    position->second == 10 &&
                    tree.size() == 1;
            }());

            // A wrong hint still puts the value in the right place. Every
            // value from 5 to 55 is tried with every hint in the tree.
            static_assert([] {
                for (int value = 5; value <= 55; value += 5) {
                    for (std::size_t hint = 0; hint <= 5; ++hint) {
                        collections::btree<int> tree{30, 10, 50, 20, 40};
                        const auto position = tree.emplace_hint(
                            std::next(tree.cbegin(), hint),
                            value
                        );

                        std::vector<int> expected;
                        for (int i = 5; i <= 55; i += 5) {
                            if (i % 10 == 0 || i == value) {
                                expected.push_back(i);
                            }
                        }

                        if (*position != value ||
                            to_vector(tree) != expected ||
                            tree.size() != expected.size() ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // Values given in order with an end() hint each land at the end.
            static_assert([] {
                collections::btree<int> tree;
                std::vector<int> expected;
                for (int i = 0; i < 100; ++i) {
                    const auto position = tree.emplace_hint(tree.cend(), i);
                    if (position != std::prev(tree.end()) || *position != i) {
                        return false;
                    }
                    expected.push_back(i);
                }
                return tree.size() == 100 &&
                    to_vector(tree) == expected &&
                    tree.maximum()->get() == 99;
            }());

            // Values given in reverse order with a begin() hint each land at
            // the start.
            static_assert([] {
                collections::btree<int> tree;
                std::vector<int> expected;
                for (int i = 99; i >= 0; --i) {
                    const auto position = tree.emplace_hint(tree.cbegin(), i);
                    if (position != tree.begin() || *position != i) {
                        return false;
                    }
                }
                for (int i = 0; i < 100; ++i) {
                    expected.push_back(i);
                }
                return tree.size() == 100 &&
                    to_vector(tree) == expected &&
                    tree.minimum()->get() == 0;
            }());

            // A correct hint means the tree doesn't search from the root, so
            // each insert takes a few comparisons however big the tree is.
            // Searching from the root of this lopsided tree would take
            // thousands.
            static_assert([] {
                int count = 0;
                auto tree = collections::btree<int, counting_compare>(
                    counting_compare{&count}
                );

                // Even numbers, in order, at the end.
                for (int i = 0; i < 200; i += 2) {
                    static_cast<void>(tree.emplace_hint(tree.cend(), i));
                }
                const bool cheap_at_end = count <= 2 * 100;

                // Odd numbers, each right before the next even number.
                count = 0;
                for (
                    auto it = std::next(tree.cbegin());
                    it != tree.cend();
                    ++it
                ) {
                    static_cast<void>(tree.emplace_hint(it, *it - 1));
                }
                const bool cheap_before = count <= 3 * 99;

                // One more odd number, right after the last even number.
                count = 0;
                static_cast<void>(
                    tree.emplace_hint(std::prev(tree.cend()), 199)
                );
                const bool cheap_after = count <= 3;

                // A value equivalent to the hint is found right there.
                count = 0;
                const auto hundred = std::next(tree.cbegin(), 100);
                const auto same = tree.emplace_hint(hundred, 100);
                const bool cheap_same = count <= 2 && &*same == &*hundred;

                std::vector<int> expected;
                for (int i = 0; i < 200; ++i) {
                    expected.push_back(i);
                }
                return cheap_at_end &&
                    cheap_before &&
                    cheap_after &&
                    cheap_same &&
                    to_vector(tree) == expected;
            }());

            // The tree's comparator decides the order, what "before" and
            // "after" the hint mean, and what counts as the same value.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                static_cast<void>(tree.emplace_hint(tree.cend(), 8));
                static_cast<void>(tree.emplace_hint(tree.cend(), 3));
                const auto five =
                    tree.emplace_hint(std::next(tree.cbegin()), 5);
                const auto again = tree.emplace_hint(tree.cbegin(), 3);
                return *five == 5 &&
                    *again == 3 &&
                    again == std::prev(tree.end()) &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // A mutable iterator works as the hint too.
            static_assert([] {
                collections::btree<int> tree{1, 3};
                const auto position = tree.emplace_hint(
                    std::next(tree.begin()),
                    2
                );
                return *position == 2 &&
                    to_vector(tree) == std::vector{1, 2, 3};
            }());

            // The element is built in place from the arguments...
            static_assert([] {
                collections::btree<std::pair<int, int>> tree;
                const auto position = tree.emplace_hint(tree.cend(), 1, 2);
                return position->first == 1 && position->second == 2;
            }());

            static_assert([] {
                collections::btree<std::string> tree;
                const auto position = tree.emplace_hint(tree.cend(), 3, 'x');
                return *position == "xxx";
            }());

            // ...or default-constructed when there aren't any.
            static_assert([] {
                collections::btree<int> tree;
                const auto position = tree.emplace_hint(tree.cend());
                return *position == 0 && tree.size() == 1;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    static_cast<void>(tree.emplace_hint(tree.cend(), 3));
                    static_cast<void>(tree.emplace_hint(tree.cend(), 5));
                    const bool two = live == 2;
                    static_cast<void>(tree.emplace_hint(tree.cbegin(), 5));
                    static_cast<void>(tree.emplace_hint(tree.cend(), 3));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Lvalues are copied, rvalues are moved.
            std::string word = "pear";
            collections::btree<std::string> words;
            static_cast<void>(words.emplace_hint(words.cend(), word));

            EXPECT_EQ(word, "pear");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            auto pointer = std::make_unique<int>(7);
            int* const address = pointer.get();
            const auto position =
                pointers.emplace_hint(pointers.cend(), std::move(pointer));

            EXPECT_EQ(pointer, nullptr);
            EXPECT_EQ(position->get(), address);

            // If the element's constructor throws, the tree is left as it
            // was and the node's memory is given back.
            struct picky {
                int value;

                explicit picky(const int value) : value(value) {
                    if (value < 0) {
                        throw std::invalid_argument("negative");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                static_cast<void>(tree.emplace_hint(tree.cend(), 1));
                static_cast<void>(tree.emplace_hint(tree.cend(), 2));

                EXPECT_THROW(
                    static_cast<void>(tree.emplace_hint(tree.cbegin(), -1)),
                    std::invalid_argument
                );
                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.minimum()->get().value, 1);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed, with a good hint or a bad one.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                static_cast<void>(tree.emplace(5));
                static_cast<void>(tree.emplace(3));
                static_cast<void>(tree.emplace(8));

                armed = true;
                EXPECT_THROW(
                    static_cast<void>(
                        tree.emplace_hint(std::next(tree.cbegin()), 4)
                    ),
                    std::runtime_error
                );
                EXPECT_THROW(
                    static_cast<void>(tree.emplace_hint(tree.cend(), 4)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(tree.size(), 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));
                EXPECT_EQ(tree.minimum()->get(), 3);
                EXPECT_EQ(tree.maximum()->get(), 8);

                // The tree still works afterwards.
                EXPECT_EQ(
                    *tree.emplace_hint(std::next(tree.cbegin()), 4),
                    4
                );
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__insert_copy) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // Counts how many times it's copied.
            struct copy_counter {
                int value;

                int* copies;

                constexpr copy_counter(
                    const int value,
                    int* const copies
                ) noexcept : value(value), copies(copies) {}

                constexpr copy_counter(
                    const copy_counter& other
                ) noexcept : value(other.value), copies(other.copies) {
                    ++*this->copies;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const copy_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns the position of the element and whether it was
            // inserted. It can throw, since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<const int&>()
                        )
                    ),
                    std::pair<collections::btree<int>::iterator, bool>
                >
            );

            static_assert(
                !noexcept(
                    std::declval<collections::btree<int>&>().insert(
                        std::declval<const int&>()
                    )
                )
            );

            // A new value is inserted, and the iterator points at it.
            static_assert([] {
                collections::btree<int> tree;
                const int value = 5;
                const auto [position, inserted] = tree.insert(value);
                return inserted &&
                    position != tree.end() &&
                    *position == 5 &&
                    tree.size() == 1 &&
                    to_vector(tree) == std::vector{5};
            }());

            // Each returned iterator points at its own value, in place in
            // the tree.
            static_assert([] {
                collections::btree<int> tree{1, 3, 8};
                const int value = 5;
                const auto [position, inserted] = tree.insert(value);
                return inserted &&
                    *position == 5 &&
                    *std::prev(position) == 3 &&
                    *std::next(position) == 8 &&
                    position == std::next(tree.begin(), 2);
            }());

            // Non-const lvalues are accepted too.
            static_assert([] {
                collections::btree<int> tree;
                int value = 5;
                const auto [position, inserted] = tree.insert(value);
                return inserted && *position == 5 && value == 5;
            }());

            // A value the tree already holds isn't inserted again. The
            // iterator points at the element that was already there. (At
            // compile time, a leaked node for the rejected value would also
            // fail this.)
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const existing = &*std::next(tree.begin());
                const int value = 5;
                const auto [position, inserted] = tree.insert(value);
                return !inserted &&
                    &*position == existing &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The element already there is kept, not replaced.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                const std::pair<int, int> first(1, 10);
                const std::pair<int, int> second(1, 20);
                static_cast<void>(tree.insert(first));
                const auto [position, inserted] = tree.insert(second);
                return !inserted &&
                    position->second == 10 &&
                    tree.size() == 1;
            }());

            // New minimums and maximums are tracked; values in between
            // leave them alone.
            static_assert([] {
                collections::btree<int> tree{5};
                const int three = 3;
                const int eight = 8;
                const int four = 4;
                static_cast<void>(tree.insert(three));
                const bool new_min = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 5;
                static_cast<void>(tree.insert(eight));
                const bool new_max = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
                static_cast<void>(tree.insert(four));
                return new_min &&
                    new_max &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Many values in a scrambled order come out sorted.
            static_assert([] {
                collections::btree<int> tree;
                bool every_iterator_right = true;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once.
                    const int value = (i * 37) % 100;
                    const auto [position, inserted] = tree.insert(value);
                    every_iterator_right = every_iterator_right &&
                        inserted &&
                        *position == value;
                }
                std::vector<int> expected;
                for (int i = 0; i < 100; ++i) {
                    expected.push_back(i);
                }
                return every_iterator_right &&
                    tree.size() == 100 &&
                    to_vector(tree) == expected;
            }());

            // The tree's comparator decides the order and what counts as the
            // same value.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                for (const int value : {5, 3, 8}) {
                    static_cast<void>(tree.insert(value));
                }
                const int value = 3;
                const auto [position, inserted] = tree.insert(value);
                return !inserted &&
                    *position == 3 &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // The value is copied exactly once into its node...
            static_assert([] {
                int copies = 0;
                collections::btree<copy_counter> tree;
                const copy_counter value(5, &copies);
                const auto [position, inserted] = tree.insert(value);
                return inserted && copies == 1 && position->value == 5;
            }());

            // ...so the tree's element is a separate object from the
            // argument, and changing one doesn't change the other.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                std::pair<int, int> value(1, 10);
                const auto [position, inserted] = tree.insert(value);
                value.second = 20;
                return inserted &&
                    &*position != &value &&
                    position->second == 10;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    const int five = 5;
                    const int three = 3;
                    static_cast<void>(tree.insert(five));
                    static_cast<void>(tree.insert(three));
                    const bool two = live == 2;
                    static_cast<void>(tree.insert(five));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Strings are copied, not moved out of the argument.
            const std::string word = "pear";
            collections::btree<std::string> words;
            const auto [position, inserted] = words.insert(word);

            EXPECT_TRUE(inserted);
            EXPECT_EQ(*position, "pear");
            EXPECT_EQ(word, "pear");
            EXPECT_NE(position->data(), word.data());

            std::string other = "apple";
            static_cast<void>(words.insert(other));

            EXPECT_EQ(other, "apple");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"apple", "pear"})
            );

            // If copying the element throws, the tree is left as it was and
            // the node's memory is given back.
            struct picky {
                int value;

                const bool* armed;

                picky(
                    const int value,
                    const bool* const armed
                ) noexcept : value(value), armed(armed) {}

                picky(
                    const picky& other
                ) : value(other.value), armed(other.armed) {
                    if (*this->armed) {
                        throw std::invalid_argument("copy");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            bool copy_armed = false;
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                const picky one(1, &copy_armed);
                const picky two(2, &copy_armed);
                const picky three(3, &copy_armed);
                static_cast<void>(tree.insert(one));
                static_cast<void>(tree.insert(two));

                copy_armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(three)),
                    std::invalid_argument
                );
                copy_armed = false;

                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.minimum()->get().value, 1);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                for (const int value : {5, 3, 8}) {
                    static_cast<void>(tree.insert(value));
                }

                const int four = 4;
                armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(four)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(tree.size(), 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));
                EXPECT_EQ(tree.minimum()->get(), 3);
                EXPECT_EQ(tree.maximum()->get(), 8);

                // The tree still works afterwards.
                EXPECT_TRUE(tree.insert(four).second);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__insert_move) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // Counts how many times it's copied and moved.
            struct move_counter {
                int value;

                int* copies;

                int* moves;

                constexpr move_counter(
                    const int value,
                    int* const copies,
                    int* const moves
                ) noexcept : value(value), copies(copies), moves(moves) {}

                constexpr move_counter(
                    const move_counter& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->copies;
                }

                constexpr move_counter(
                    move_counter&& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->moves;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const move_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns the position of the element and whether it was
            // inserted. It can throw, since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<int&&>()
                        )
                    ),
                    std::pair<collections::btree<int>::iterator, bool>
                >
            );

            static_assert(
                !noexcept(
                    std::declval<collections::btree<int>&>().insert(
                        std::declval<int&&>()
                    )
                )
            );

            // Move-only elements can be inserted, which only this overload
            // allows.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<
                            collections::btree<std::unique_ptr<int>>&
                        >().insert(std::declval<std::unique_ptr<int>&&>())
                    ),
                    std::pair<
                        collections::btree<std::unique_ptr<int>>::iterator,
                        bool
                    >
                >
            );

            // A new value is inserted, and the iterator points at it.
            static_assert([] {
                collections::btree<int> tree;
                const auto [position, inserted] = tree.insert(5);
                return inserted &&
                    position != tree.end() &&
                    *position == 5 &&
                    tree.size() == 1 &&
                    to_vector(tree) == std::vector{5};
            }());

            // Each returned iterator points at its own value, in place in
            // the tree.
            static_assert([] {
                collections::btree<int> tree{1, 3, 8};
                int value = 5;
                const auto [position, inserted] =
                    tree.insert(std::move(value));
                return inserted &&
                    *position == 5 &&
                    *std::prev(position) == 3 &&
                    *std::next(position) == 8 &&
                    position == std::next(tree.begin(), 2);
            }());

            // A value the tree already holds isn't inserted again. The
            // iterator points at the element that was already there. (At
            // compile time, a leaked node for the rejected value would also
            // fail this.)
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const existing = &*std::next(tree.begin());
                const auto [position, inserted] = tree.insert(5);
                return !inserted &&
                    &*position == existing &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The element already there is kept, not replaced.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                static_cast<void>(tree.insert(std::pair(1, 10)));
                const auto [position, inserted] =
                    tree.insert(std::pair(1, 20));
                return !inserted &&
                    position->second == 10 &&
                    tree.size() == 1;
            }());

            // New minimums and maximums are tracked; values in between
            // leave them alone.
            static_assert([] {
                collections::btree<int> tree{5};
                static_cast<void>(tree.insert(3));
                const bool new_min = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 5;
                static_cast<void>(tree.insert(8));
                const bool new_max = tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
                static_cast<void>(tree.insert(4));
                return new_min &&
                    new_max &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8;
            }());

            // Many values in a scrambled order come out sorted.
            static_assert([] {
                collections::btree<int> tree;
                bool every_iterator_right = true;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once.
                    const auto [position, inserted] =
                        tree.insert((i * 37) % 100);
                    every_iterator_right = every_iterator_right &&
                        inserted &&
                        *position == (i * 37) % 100;
                }
                std::vector<int> expected;
                for (int i = 0; i < 100; ++i) {
                    expected.push_back(i);
                }
                return every_iterator_right &&
                    tree.size() == 100 &&
                    to_vector(tree) == expected;
            }());

            // The tree's comparator decides the order and what counts as the
            // same value.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                static_cast<void>(tree.insert(5));
                static_cast<void>(tree.insert(3));
                static_cast<void>(tree.insert(8));
                const auto [position, inserted] = tree.insert(3);
                return !inserted &&
                    *position == 3 &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // An rvalue is moved exactly once into its node, and never
            // copied...
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                move_counter value(5, &copies, &moves);
                const auto [position, inserted] =
                    tree.insert(std::move(value));
                return inserted &&
                    copies == 0 &&
                    moves == 1 &&
                    position->value == 5;
            }());

            // ...and so is a temporary.
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                const auto [position, inserted] =
                    tree.insert(move_counter(5, &copies, &moves));
                return inserted && copies == 0 && moves == 1;
            }());

            // Lvalues still go to the copying overload.
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                move_counter value(5, &copies, &moves);
                static_cast<void>(tree.insert(value));
                return copies == 1 && moves == 0;
            }());

            // A value that converts to the element type is converted into a
            // temporary, which is then moved in.
            static_assert([] {
                collections::btree<std::string> tree;
                const auto [position, inserted] = tree.insert("pear");
                return inserted && *position == "pear" && tree.size() == 1;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    static_cast<void>(tree.insert(5));
                    static_cast<void>(tree.insert(3));
                    const bool two = live == 2;
                    static_cast<void>(tree.insert(5));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Move-only elements are moved in, and the tree owns them
            // afterwards.
            collections::btree<std::unique_ptr<int>> pointers;
            auto pointer = std::make_unique<int>(7);
            int* const address = pointer.get();
            const auto [position, inserted] =
                pointers.insert(std::move(pointer));

            EXPECT_TRUE(inserted);
            EXPECT_EQ(pointer, nullptr);
            EXPECT_EQ(position->get(), address);
            EXPECT_EQ(**position, 7);

            // Strings are moved: the tree takes the argument's buffer
            // rather than copying it.
            std::string word(100, 'x');
            const char* const buffer = word.data();
            collections::btree<std::string> words;
            const auto [word_position, word_inserted] =
                words.insert(std::move(word));

            EXPECT_TRUE(word_inserted);
            EXPECT_EQ(word_position->data(), buffer);
            EXPECT_EQ(*word_position, std::string(100, 'x'));

            // If moving the element throws, the tree is left as it was and
            // the node's memory is given back.
            struct picky {
                int value;

                const bool* armed;

                picky(
                    const int value,
                    const bool* const armed
                ) noexcept : value(value), armed(armed) {}

                picky(picky&& other) : value(other.value), armed(other.armed) {
                    if (*this->armed) {
                        throw std::invalid_argument("move");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            bool move_armed = false;
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                static_cast<void>(tree.insert(picky(1, &move_armed)));
                static_cast<void>(tree.insert(picky(2, &move_armed)));

                move_armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(picky(3, &move_armed))),
                    std::invalid_argument
                );
                move_armed = false;

                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.minimum()->get().value, 1);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                static_cast<void>(tree.insert(5));
                static_cast<void>(tree.insert(3));
                static_cast<void>(tree.insert(8));

                armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(4)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(tree.size(), 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));
                EXPECT_EQ(tree.minimum()->get(), 3);
                EXPECT_EQ(tree.maximum()->get(), 8);

                // The tree still works afterwards.
                EXPECT_TRUE(tree.insert(4).second);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__insert_hint_copy) {
            // Counts how many times it's copied and moved.
            struct move_counter {
                int value;

                int* copies;

                int* moves;

                constexpr move_counter(
                    const int value,
                    int* const copies,
                    int* const moves
                ) noexcept : value(value), copies(copies), moves(moves) {}

                constexpr move_counter(
                    const move_counter& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->copies;
                }

                constexpr move_counter(
                    move_counter&& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->moves;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const move_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It returns only the position of the element, unlike the
            // overload without a hint. It can throw, since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >(),
                            std::declval<const int&>()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                !noexcept(
                    std::declval<collections::btree<int>&>().insert(
                        std::declval<
                            collections::btree<int>::const_iterator
                        >(),
                        std::declval<const int&>()
                    )
                )
            );

            // A value that belongs next to the hint is inserted there, and
            // the iterator points at it.
            static_assert([] {
                collections::btree<int> tree{3, 8};
                const int five = 5;
                const int one = 1;
                const int nine = 9;
                const auto middle =
                    tree.insert(std::next(tree.cbegin()), five);
                const auto low = tree.insert(tree.cbegin(), one);
                const auto high = tree.insert(tree.cend(), nine);
                return *middle == 5 &&
                    *std::prev(middle) == 3 &&
                    *std::next(middle) == 8 &&
                    low == tree.begin() &&
                    high == std::prev(tree.end()) &&
                    to_vector(tree) == std::vector{1, 3, 5, 8, 9} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 9;
            }());

            // A wrong hint still puts the value in the right place. Every
            // value from 5 to 55 is tried with every hint in the tree.
            static_assert([] {
                for (int value = 5; value <= 55; value += 5) {
                    for (std::size_t hint = 0; hint <= 5; ++hint) {
                        collections::btree<int> tree{30, 10, 50, 20, 40};
                        const int copy = value;
                        const auto position = tree.insert(
                            std::next(tree.cbegin(), hint),
                            copy
                        );

                        std::vector<int> expected;
                        for (int i = 5; i <= 55; i += 5) {
                            if (i % 10 == 0 || i == value) {
                                expected.push_back(i);
                            }
                        }

                        if (*position != value ||
                            to_vector(tree) != expected ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // A value the tree already holds isn't inserted again, whether
            // it's at the hint or somewhere else. The iterator points at the
            // element that was already there.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto five = std::next(tree.cbegin());
                const int* const existing = &*five;
                const int value = 5;
                const auto at_hint = tree.insert(five, value);
                const auto far_away = tree.insert(tree.cend(), value);
                return &*at_hint == existing &&
                    &*far_away == existing &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The hint is used: with a correct one, each insert takes a few
            // comparisons rather than a search from the root of this
            // lopsided tree.
            static_assert([] {
                int count = 0;
                auto tree = collections::btree<int, counting_compare>(
                    counting_compare{&count}
                );

                // Even numbers, in order, at the end.
                for (int i = 0; i < 200; i += 2) {
                    const int value = i;
                    static_cast<void>(tree.insert(tree.cend(), value));
                }
                const bool cheap_at_end = count <= 2 * 100;

                // Odd numbers, each right before the next even number.
                count = 0;
                for (
                    auto it = std::next(tree.cbegin());
                    it != tree.cend();
                    ++it
                ) {
                    const int value = *it - 1;
                    static_cast<void>(tree.insert(it, value));
                }
                return cheap_at_end &&
                    count <= 3 * 99 &&
                    tree.size() == 199;
            }());

            // The tree's comparator decides the order and what "before" and
            // "after" the hint mean.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    {8, 3},
                    std::greater<int>()
                );
                const int value = 5;
                const auto position =
                    tree.insert(std::next(tree.cbegin()), value);
                return *position == 5 &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // The value is copied exactly once into its node, and never
            // moved.
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                const move_counter value(5, &copies, &moves);
                const auto position = tree.insert(tree.cend(), value);
                return copies == 1 && moves == 0 && position->value == 5;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    const int three = 3;
                    const int five = 5;
                    static_cast<void>(tree.insert(tree.cend(), three));
                    static_cast<void>(tree.insert(tree.cend(), five));
                    const bool two = live == 2;
                    static_cast<void>(tree.insert(tree.cbegin(), five));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Strings are copied, not moved out of the argument.
            const std::string word = "pear";
            collections::btree<std::string> words;
            const auto position = words.insert(words.cend(), word);

            EXPECT_EQ(*position, "pear");
            EXPECT_EQ(word, "pear");
            EXPECT_NE(position->data(), word.data());

            // If copying the element throws, the tree is left as it was and
            // the node's memory is given back.
            struct picky {
                int value;

                const bool* armed;

                picky(
                    const int value,
                    const bool* const armed
                ) noexcept : value(value), armed(armed) {}

                picky(
                    const picky& other
                ) : value(other.value), armed(other.armed) {
                    if (*this->armed) {
                        throw std::invalid_argument("copy");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            bool copy_armed = false;
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                const picky one(1, &copy_armed);
                const picky two(2, &copy_armed);
                const picky three(3, &copy_armed);
                static_cast<void>(tree.insert(tree.cend(), one));
                static_cast<void>(tree.insert(tree.cend(), two));

                copy_armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(tree.cend(), three)),
                    std::invalid_argument
                );
                copy_armed = false;

                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed, with a good hint or a bad one.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                for (const int value : {5, 3, 8}) {
                    static_cast<void>(tree.insert(value));
                }

                const int four = 4;
                armed = true;
                EXPECT_THROW(
                    static_cast<void>(
                        tree.insert(std::next(tree.cbegin()), four)
                    ),
                    std::runtime_error
                );
                EXPECT_THROW(
                    static_cast<void>(tree.insert(tree.cend(), four)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));

                // The tree still works afterwards.
                EXPECT_EQ(*tree.insert(std::next(tree.cbegin()), four), 4);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__insert_hint_move) {
            // Counts how many times it's copied and moved.
            struct move_counter {
                int value;

                int* copies;

                int* moves;

                constexpr move_counter(
                    const int value,
                    int* const copies,
                    int* const moves
                ) noexcept : value(value), copies(copies), moves(moves) {}

                constexpr move_counter(
                    const move_counter& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->copies;
                }

                constexpr move_counter(
                    move_counter&& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->moves;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const move_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It returns only the position of the element. It can throw,
            // since it allocates.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >(),
                            std::declval<int&&>()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            static_assert(
                !noexcept(
                    std::declval<collections::btree<int>&>().insert(
                        std::declval<
                            collections::btree<int>::const_iterator
                        >(),
                        std::declval<int&&>()
                    )
                )
            );

            // Move-only elements can be inserted with a hint.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<
                            collections::btree<std::unique_ptr<int>>&
                        >().insert(
                            std::declval<
                                collections::btree<
                                    std::unique_ptr<int>
                                >::const_iterator
                            >(),
                            std::declval<std::unique_ptr<int>&&>()
                        )
                    ),
                    collections::btree<std::unique_ptr<int>>::iterator
                >
            );

            // A value that belongs next to the hint is inserted there, and
            // the iterator points at it.
            static_assert([] {
                collections::btree<int> tree{3, 8};
                const auto middle = tree.insert(std::next(tree.cbegin()), 5);
                const auto low = tree.insert(tree.cbegin(), 1);
                const auto high = tree.insert(tree.cend(), 9);
                return *middle == 5 &&
                    *std::prev(middle) == 3 &&
                    *std::next(middle) == 8 &&
                    low == tree.begin() &&
                    high == std::prev(tree.end()) &&
                    to_vector(tree) == std::vector{1, 3, 5, 8, 9} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 9;
            }());

            // A wrong hint still puts the value in the right place. Every
            // value from 5 to 55 is tried with every hint in the tree.
            static_assert([] {
                for (int value = 5; value <= 55; value += 5) {
                    for (std::size_t hint = 0; hint <= 5; ++hint) {
                        collections::btree<int> tree{30, 10, 50, 20, 40};
                        int copy = value;
                        const auto position = tree.insert(
                            std::next(tree.cbegin(), hint),
                            std::move(copy)
                        );

                        std::vector<int> expected;
                        for (int i = 5; i <= 55; i += 5) {
                            if (i % 10 == 0 || i == value) {
                                expected.push_back(i);
                            }
                        }

                        if (*position != value ||
                            to_vector(tree) != expected ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // A value the tree already holds isn't inserted again, whether
            // it's at the hint or somewhere else. The iterator points at the
            // element that was already there.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto five = std::next(tree.cbegin());
                const int* const existing = &*five;
                const auto at_hint = tree.insert(five, 5);
                const auto far_away = tree.insert(tree.cend(), 5);
                return &*at_hint == existing &&
                    &*far_away == existing &&
                    tree.size() == 3 &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The hint is used: with a correct one, each insert takes a few
            // comparisons rather than a search from the root of this
            // lopsided tree.
            static_assert([] {
                int count = 0;
                auto tree = collections::btree<int, counting_compare>(
                    counting_compare{&count}
                );

                // Even numbers, in order, at the end.
                for (int i = 0; i < 200; i += 2) {
                    static_cast<void>(tree.insert(tree.cend(), int(i)));
                }
                const bool cheap_at_end = count <= 2 * 100;

                // Odd numbers, each right before the next even number.
                count = 0;
                for (
                    auto it = std::next(tree.cbegin());
                    it != tree.cend();
                    ++it
                ) {
                    static_cast<void>(tree.insert(it, *it - 1));
                }
                return cheap_at_end &&
                    count <= 3 * 99 &&
                    tree.size() == 199;
            }());

            // The tree's comparator decides the order and what "before" and
            // "after" the hint mean.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    {8, 3},
                    std::greater<int>()
                );
                const auto position = tree.insert(std::next(tree.cbegin()), 5);
                return *position == 5 &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // An rvalue is moved exactly once into its node, and never
            // copied...
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                move_counter value(5, &copies, &moves);
                const auto position =
                    tree.insert(tree.cend(), std::move(value));
                return copies == 0 && moves == 1 && position->value == 5;
            }());

            // ...while an lvalue still goes to the copying overload.
            static_assert([] {
                int copies = 0;
                int moves = 0;
                collections::btree<move_counter> tree;
                move_counter value(5, &copies, &moves);
                static_cast<void>(tree.insert(tree.cend(), value));
                return copies == 1 && moves == 0;
            }());

            // A value that converts to the element type is converted into a
            // temporary, which is then moved in.
            static_assert([] {
                collections::btree<std::string> tree;
                const auto position = tree.insert(tree.cend(), "pear");
                return *position == "pear" && tree.size() == 1;
            }());

            // Every node comes from the tree's allocator, and a rejected
            // value's node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    static_cast<void>(tree.insert(tree.cend(), 3));
                    static_cast<void>(tree.insert(tree.cend(), 5));
                    const bool two = live == 2;
                    static_cast<void>(tree.insert(tree.cbegin(), 5));
                    if (!two || live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Move-only elements are moved in, and the tree owns them
            // afterwards.
            collections::btree<std::unique_ptr<int>> pointers;
            auto pointer = std::make_unique<int>(7);
            int* const address = pointer.get();
            const auto position =
                pointers.insert(pointers.cend(), std::move(pointer));

            EXPECT_EQ(pointer, nullptr);
            EXPECT_EQ(position->get(), address);

            // Strings are moved: the tree takes the argument's buffer
            // rather than copying it.
            std::string word(100, 'x');
            const char* const buffer = word.data();
            collections::btree<std::string> words;
            const auto word_position =
                words.insert(words.cend(), std::move(word));

            EXPECT_EQ(word_position->data(), buffer);

            // If moving the element throws, the tree is left as it was and
            // the node's memory is given back.
            struct picky {
                int value;

                const bool* armed;

                picky(
                    const int value,
                    const bool* const armed
                ) noexcept : value(value), armed(armed) {}

                picky(picky&& other) : value(other.value), armed(other.armed) {
                    if (*this->armed) {
                        throw std::invalid_argument("move");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            bool move_armed = false;
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));
                static_cast<void>(
                    tree.insert(tree.cend(), picky(1, &move_armed))
                );
                static_cast<void>(
                    tree.insert(tree.cend(), picky(2, &move_armed))
                );

                move_armed = true;
                EXPECT_THROW(
                    static_cast<void>(
                        tree.insert(tree.cend(), picky(3, &move_armed))
                    ),
                    std::invalid_argument
                );
                move_armed = false;

                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);

            // If the comparator throws, the tree is left as it was and the
            // new node is destroyed, with a good hint or a bad one.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int compare_live = 0;
            {
                collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                > tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&compare_live)
                );
                static_cast<void>(tree.insert(5));
                static_cast<void>(tree.insert(3));
                static_cast<void>(tree.insert(8));

                armed = true;
                EXPECT_THROW(
                    static_cast<void>(
                        tree.insert(std::next(tree.cbegin()), 4)
                    ),
                    std::runtime_error
                );
                EXPECT_THROW(
                    static_cast<void>(tree.insert(tree.cend(), 4)),
                    std::runtime_error
                );
                armed = false;

                EXPECT_EQ(compare_live, 3);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));

                // The tree still works afterwards.
                EXPECT_EQ(*tree.insert(std::next(tree.cbegin()), 4), 4);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(compare_live, 0);
        }

        TEST_F(btree_test, methods__insert_input_iter) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // It returns nothing.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<const int*>(),
                            std::declval<const int*>()
                        )
                    ),
                    void
                >
            );

            // An empty range changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                tree.insert(
                    std::begin(distinct_ints),
                    std::begin(distinct_ints)
                );
                return to_vector(tree) == std::vector{3, 5};
            }());

            // Every element is inserted, in sorted order.
            static_assert([] {
                collections::btree<int> tree;
                tree.insert(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                );
                return tree.size() == 5 &&
                    to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8;
            }());

            // The elements are added to what's already there.
            static_assert([] {
                collections::btree<int> tree{2, 9};
                tree.insert(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                );
                return to_vector(tree) == std::vector{1, 2, 3, 4, 5, 8, 9} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 9;
            }());

            // Values repeated in the range, or already in the tree, are
            // stored once. (At compile time, a leaked node for a rejected
            // value would also fail this.)
            static_assert([] {
                collections::btree<int> tree{3, 7};
                tree.insert(
                    std::begin(repeated_ints),
                    std::end(repeated_ints)
                );
                return tree.size() == 4 &&
                    to_vector(tree) == std::vector{1, 2, 3, 7};
            }());

            // Elements already in the tree are kept, and the first of
            // several equivalent values in the range wins.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                const std::pair<int, int> existing(1, 10);
                static_cast<void>(tree.insert(existing));
                const std::array<std::pair<int, int>, 3> values{{
                    {1, 20},
                    {2, 30},
                    {2, 40}
                }};
                tree.insert(values.begin(), values.end());
                return tree.size() == 2 &&
                    tree.begin()->second == 10 &&
                    std::next(tree.begin())->second == 30;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                tree.insert(
                    std::begin(distinct_ints),
                    std::end(distinct_ints)
                );
                return to_vector(tree) == std::vector{8, 5, 4, 3, 1};
            }());

            // Inserting a tree's own elements changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                tree.insert(tree.cbegin(), tree.cend());
                return to_vector(tree) == std::vector{3, 5, 8};
            }());

            // Elements are constructed from the iterator's value type.
            static_assert([] {
                collections::btree<std::string> tree;
                tree.insert(std::begin(words), std::end(words));
                return tree.size() == 3 &&
                    tree.minimum()->get() == "apple" &&
                    tree.maximum()->get() == "pear";
            }());

            // Every node comes from the tree's allocator, and rejected
            // values' nodes are given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    tree.insert(
                        std::begin(repeated_ints),
                        std::end(repeated_ints)
                    );
                    if (live != 3) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Lvalues are copied out of the range, not moved...
            std::vector<std::string> strings = {"pear", "apple", "fig"};
            collections::btree<std::string> words_tree;
            words_tree.insert(strings.begin(), strings.end());

            EXPECT_EQ(
                to_vector(words_tree),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );
            EXPECT_EQ(
                strings,
                (std::vector<std::string>{"pear", "apple", "fig"})
            );

            // ...and a move iterator moves them.
            std::vector<std::unique_ptr<int>> pointers;
            pointers.push_back(std::make_unique<int>(1));
            pointers.push_back(std::make_unique<int>(2));
            collections::btree<std::unique_ptr<int>> owners;
            owners.insert(
                std::make_move_iterator(pointers.begin()),
                std::make_move_iterator(pointers.end())
            );

            EXPECT_EQ(owners.size(), 2);
            EXPECT_EQ(pointers[0], nullptr);
            EXPECT_EQ(pointers[1], nullptr);

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            collections::btree<int> numbers{2, 4};
            numbers.insert(
                std::istream_iterator<int>(input),
                std::istream_iterator<int>()
            );

            EXPECT_EQ(to_vector(numbers), (std::vector<int>{1, 2, 3, 4}));

            // If building an element throws partway through, the elements
            // inserted before it stay, and nothing leaks.
            struct picky {
                int value;

                explicit picky(const int value) : value(value) {
                    if (value < 0) {
                        throw std::invalid_argument("negative");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            const int values[] = {1, 2, -1, 3};
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));

                EXPECT_THROW(
                    tree.insert(std::begin(values), std::end(values)),
                    std::invalid_argument
                );
                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.minimum()->get().value, 1);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);
        }

        TEST_F(btree_test, methods__insert_init_list) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // Counts how many times it's copied.
            struct copy_counter {
                int value;

                int* copies;

                constexpr copy_counter(
                    const int value,
                    int* const copies
                ) noexcept : value(value), copies(copies) {}

                constexpr copy_counter(
                    const copy_counter& other
                ) noexcept : value(other.value), copies(other.copies) {
                    ++*this->copies;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const copy_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns nothing.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<std::initializer_list<int>>()
                        )
                    ),
                    void
                >
            );

            // An empty list changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                tree.insert({});
                return to_vector(tree) == std::vector{3, 5};
            }());

            // Every element is inserted, in sorted order.
            static_assert([] {
                collections::btree<int> tree;
                tree.insert({5, 3, 8, 1, 4});
                return tree.size() == 5 &&
                    to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8;
            }());

            // Unlike assigning a list, the elements are added to what's
            // already there.
            static_assert([] {
                collections::btree<int> tree{2, 9};
                tree.insert({5, 3});
                return to_vector(tree) == std::vector{2, 3, 5, 9};
            }());

            // Values repeated in the list, or already in the tree, are stored
            // once. (At compile time, a leaked node for a rejected value
            // would also fail this.)
            static_assert([] {
                collections::btree<int> tree{3, 7};
                tree.insert({2, 1, 2, 3, 1, 3});
                return tree.size() == 4 &&
                    to_vector(tree) == std::vector{1, 2, 3, 7};
            }());

            // Elements already in the tree are kept, and the first of
            // several equivalent values in the list wins.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                const std::pair<int, int> existing(1, 10);
                static_cast<void>(tree.insert(existing));
                tree.insert({{1, 20}, {2, 30}, {2, 40}});
                return tree.size() == 2 &&
                    tree.begin()->second == 10 &&
                    std::next(tree.begin())->second == 30;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                tree.insert({5, 3, 8, 1, 4});
                return to_vector(tree) == std::vector{8, 5, 4, 3, 1};
            }());

            // Each element is copied out of the list exactly once.
            static_assert([] {
                int copies = 0;
                collections::btree<copy_counter> tree;
                tree.insert({
                    copy_counter(2, &copies),
                    copy_counter(1, &copies),
                    copy_counter(3, &copies)
                });
                return copies == 3 && tree.size() == 3;
            }());

            // Every node comes from the tree's allocator, and rejected
            // values' nodes are given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    tree.insert({2, 1, 2, 3, 1, 3});
                    if (live != 3) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // A braced list of strings picks this overload, rather than
            // building one string from the two pointers.
            collections::btree<std::string> words_tree{"kiwi"};
            words_tree.insert({"pear", "apple"});

            EXPECT_EQ(
                to_vector(words_tree),
                (std::vector<std::string>{"apple", "kiwi", "pear"})
            );

            // If copying an element throws partway through, the elements
            // inserted before it stay, and nothing leaks.
            struct picky {
                int value;

                const bool* armed;

                picky(
                    const int value,
                    const bool* const armed
                ) noexcept : value(value), armed(armed) {}

                picky(
                    const picky& other
                ) : value(other.value), armed(other.armed) {
                    if (*this->armed && this->value < 0) {
                        throw std::invalid_argument("copy");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            bool armed = true;
            int picky_live = 0;
            {
                auto tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));

                EXPECT_THROW(
                    tree.insert({
                        picky(1, &armed),
                        picky(2, &armed),
                        picky(-1, &armed),
                        picky(3, &armed)
                    }),
                    std::invalid_argument
                );
                EXPECT_EQ(tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
                EXPECT_EQ(tree.maximum()->get().value, 2);
            }
            EXPECT_EQ(picky_live, 0);
        }

        TEST_F(btree_test, methods__insert_node) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // It returns where the value is, whether the node went in, and
            // the node if it didn't.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<
                                collections::btree<int>::node_type&&
                            >()
                        )
                    ),
                    collections::btree<int>::insert_return_type<
                        collections::btree<int>::iterator,
                        collections::btree<int>::node_type
                    >
                >
            );

            // Inserting an empty handle does nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                collections::btree<int>::node_type handle;
                const auto result = tree.insert(std::move(handle));
                return result.position == tree.end() &&
                    !result.inserted &&
                    result.node.empty() &&
                    to_vector(tree) == std::vector{3, 5};
            }());

            // A node from another tree goes in, and the handle is left
            // empty.
            static_assert([] {
                collections::btree<int> source{4, 7};
                collections::btree<int> tree{1, 5, 9};
                auto handle = source.extract(source.cbegin());
                const auto result = tree.insert(std::move(handle));
                return result.inserted &&
                    *result.position == 4 &&
                    *std::prev(result.position) == 1 &&
                    *std::next(result.position) == 5 &&
                    result.node.empty() &&
                    handle.empty() &&
                    tree.size() == 4 &&
                    to_vector(tree) == std::vector{1, 4, 5, 9} &&
                    to_vector(source) == std::vector{7};
            }());

            // The node itself moves over: the element keeps its address, and
            // no node is made or freed.
            static_assert([] {
                int live = 0;
                {
                    using tree_type = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >;
                    auto source = tree_type(counting_allocator<int>(&live));
                    auto tree = tree_type(counting_allocator<int>(&live));
                    static_cast<void>(source.insert(4));
                    static_cast<void>(tree.insert(1));
                    const int* const address = &*source.begin();
                    const int before = live;
                    const auto result =
                        tree.insert(source.extract(source.cbegin()));
                    if (&*result.position != address || live != before) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // The value can be changed while it's out of the tree, and goes
            // back in at its new place.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                auto handle = tree.extract(std::next(tree.cbegin()));
                *handle = 7;
                const auto result = tree.insert(std::move(handle));
                return result.inserted &&
                    *result.position == 7 &&
                    to_vector(tree) == std::vector{1, 7, 9};
            }());

            // If the tree already holds an equivalent value, nothing goes
            // in: the iterator points at the element already there, and the
            // node comes back in the result. (At compile time, a leaked node
            // would also fail this.)
            static_assert([] {
                using tree_type = collections::btree<
                    std::pair<int, int>,
                    by_first
                >;
                tree_type source;
                tree_type tree;
                static_cast<void>(source.emplace(1, 20));
                static_cast<void>(tree.emplace(1, 10));
                const auto* const existing = &*tree.begin();
                auto result = tree.insert(source.extract(source.cbegin()));
                return !result.inserted &&
                    &*result.position == existing &&
                    result.position->second == 10 &&
                    !result.node.empty() &&
                    (*result.node).second == 20 &&
                    tree.size() == 1 &&
                    source.empty();
            }());

            // A node handed back can still go into another tree.
            static_assert([] {
                collections::btree<int> source{5};
                collections::btree<int> full{5};
                collections::btree<int> other;
                auto rejected = full.insert(source.extract(source.cbegin()));
                const auto result = other.insert(std::move(rejected.node));
                return !rejected.inserted &&
                    result.inserted &&
                    to_vector(other) == std::vector{5};
            }());

            // New minimums and maximums are tracked.
            static_assert([] {
                collections::btree<int> source{1, 9};
                collections::btree<int> tree{5};
                static_cast<void>(
                    tree.insert(source.extract(source.cbegin()))
                );
                const bool new_min = tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 5;
                static_cast<void>(
                    tree.insert(source.extract(source.cbegin()))
                );
                return new_min &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 9 &&
                    *std::prev(tree.end()) == 9;
            }());

            // Every node can be moved from one tree to another, in any
            // order, and they come out sorted.
            static_assert([] {
                collections::btree<int> source;
                for (int i = 0; i < 50; ++i) {
                    static_cast<void>(source.insert((i * 37) % 50));
                }
                collections::btree<int> tree;
                while (!source.empty()) {
                    // Take from the middle each time.
                    const auto middle = std::next(
                        source.cbegin(),
                        static_cast<std::ptrdiff_t>(source.size() / 2)
                    );
                    if (!tree.insert(source.extract(middle)).inserted) {
                        return false;
                    }
                }
                std::vector<int> expected;
                for (int i = 0; i < 50; ++i) {
                    expected.push_back(i);
                }
                return to_vector(tree) == expected && tree.size() == 50;
            }());

            // The tree's comparator decides the order and what counts as the
            // same value.
            static_assert([] {
                using tree_type = collections::btree<int, std::greater<int>>;
                tree_type source({3, 8}, std::greater<int>());
                tree_type tree({5, 3}, std::greater<int>());
                const auto eight =
                    tree.insert(source.extract(source.cbegin()));
                const auto three =
                    tree.insert(source.extract(source.cbegin()));
                return eight.inserted &&
                    !three.inserted &&
                    to_vector(tree) == std::vector{8, 5, 3};
            }());

            // Move-only elements aren't moved at all; the node carries them.
            collections::btree<std::unique_ptr<int>> owners;
            collections::btree<std::unique_ptr<int>> others;
            static_cast<void>(owners.insert(std::make_unique<int>(7)));
            int* const address = owners.begin()->get();
            const auto result = others.insert(owners.extract(owners.cbegin()));

            EXPECT_TRUE(result.inserted);
            EXPECT_EQ(result.position->get(), address);
            EXPECT_TRUE(owners.empty());

            // If the comparator throws, the tree is left as it was and the
            // handle still owns its node.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int live = 0;
            {
                using tree_type = collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                >;
                tree_type source(
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );
                tree_type tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );
                static_cast<void>(source.insert(4));
                for (const int value : {5, 3, 8}) {
                    static_cast<void>(tree.insert(value));
                }

                auto handle = source.extract(source.cbegin());
                armed = true;
                EXPECT_THROW(
                    static_cast<void>(tree.insert(std::move(handle))),
                    std::runtime_error
                );
                armed = false;

                EXPECT_FALSE(handle.empty());
                EXPECT_EQ(*handle, 4);
                EXPECT_EQ(live, 4);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));

                // The tree, and the handle, still work afterwards.
                EXPECT_TRUE(tree.insert(std::move(handle)).inserted);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(live, 0);
        }

        TEST_F(btree_test, methods__insert_hint_node) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It returns only the position of the value.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >(),
                            std::declval<
                                collections::btree<int>::node_type&&
                            >()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            // Inserting an empty handle does nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                collections::btree<int>::node_type handle;
                const auto position =
                    tree.insert(tree.cbegin(), std::move(handle));
                return position == tree.end() &&
                    handle.empty() &&
                    to_vector(tree) == std::vector{3, 5};
            }());

            // A node that belongs next to the hint goes in there; the
            // element keeps its address, and the handle is left empty.
            static_assert([] {
                collections::btree<int> source{4, 6};
                collections::btree<int> tree{3, 5, 8};
                auto four = source.extract(source.cbegin());
                const int* const address = &*four;
                const auto position =
                    tree.insert(std::next(tree.cbegin()), std::move(four));
                auto six = source.extract(source.cbegin());
                const auto after =
                    tree.insert(std::next(tree.cbegin(), 2), std::move(six));
                return &*position == address &&
                    four.empty() &&
                    six.empty() &&
                    *std::prev(position) == 3 &&
                    *std::next(position) == 5 &&
                    *after == 6 &&
                    to_vector(tree) == std::vector{3, 4, 5, 6, 8};
            }());

            // A wrong hint still puts the node in the right place. Every
            // value from 5 to 55 is tried with every hint in the tree.
            static_assert([] {
                for (int value = 5; value <= 55; value += 5) {
                    for (std::ptrdiff_t hint = 0; hint <= 5; ++hint) {
                        collections::btree<int> source{value};
                        collections::btree<int> tree{30, 10, 50, 20, 40};
                        const auto position = tree.insert(
                            std::next(tree.cbegin(), hint),
                            source.extract(source.cbegin())
                        );

                        std::vector<int> expected;
                        for (int i = 5; i <= 55; i += 5) {
                            if (i % 10 == 0 || i == value) {
                                expected.push_back(i);
                            }
                        }

                        if (*position != value ||
                            to_vector(tree) != expected ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // If the tree already holds an equivalent value, the iterator
            // points at it and the handle keeps its node.
            static_assert([] {
                collections::btree<int> source{5};
                collections::btree<int> tree{3, 5, 8};
                const int* const existing = &*std::next(tree.begin());
                auto handle = source.extract(source.cbegin());
                const auto position =
                    tree.insert(std::next(tree.cbegin()), std::move(handle));
                return &*position == existing &&
                    !handle.empty() &&
                    *handle == 5 &&
                    tree.size() == 3;
            }());

            // No node is made or freed along the way.
            static_assert([] {
                int live = 0;
                {
                    using tree_type = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >;
                    auto source = tree_type(counting_allocator<int>(&live));
                    auto tree = tree_type(counting_allocator<int>(&live));
                    static_cast<void>(source.insert(9));
                    static_cast<void>(tree.insert(1));
                    const int before = live;
                    static_cast<void>(
                        tree.insert(
                            tree.cend(),
                            source.extract(source.cbegin())
                        )
                    );
                    if (live != before) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // The hint is used: with a correct one, each insert takes a few
            // comparisons rather than a search from the root of this
            // lopsided tree.
            static_assert([] {
                int count = 0;
                using tree_type = collections::btree<int, counting_compare>;
                tree_type source(counting_compare{&count});
                tree_type tree(counting_compare{&count});
                for (int i = 0; i < 100; ++i) {
                    static_cast<void>(source.insert(source.cend(), i));
                }

                // Moving them over in order, each at the end.
                count = 0;
                while (!source.empty()) {
                    static_cast<void>(
                        tree.insert(
                            tree.cend(),
                            source.extract(source.cbegin())
                        )
                    );
                }
                return count <= 2 * 100 && tree.size() == 100;
            }());

            // If the comparator throws, the tree is left as it was and the
            // handle still owns its node.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            bool armed = false;
            int live = 0;
            {
                using tree_type = collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                >;
                tree_type source(
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );
                tree_type tree(
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );
                static_cast<void>(source.insert(4));
                for (const int value : {5, 3, 8}) {
                    static_cast<void>(tree.insert(value));
                }

                auto handle = source.extract(source.cbegin());
                armed = true;
                EXPECT_THROW(
                    static_cast<void>(
                        tree.insert(
                            std::next(tree.cbegin()),
                            std::move(handle)
                        )
                    ),
                    std::runtime_error
                );
                armed = false;

                EXPECT_FALSE(handle.empty());
                EXPECT_EQ(live, 4);
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 5, 8}));

                // The tree, and the handle, still work afterwards.
                EXPECT_EQ(
                    *tree.insert(std::next(tree.cbegin()), std::move(handle)),
                    4
                );
                EXPECT_EQ(to_vector(tree), (std::vector<int>{3, 4, 5, 8}));
            }
            EXPECT_EQ(live, 0);
        }

        TEST_F(btree_test, methods__insert_range) {
            // Compares pairs by their first member only, so two pairs can be
            // "the same" to the tree while still being told apart.
            struct by_first {
                [[nodiscard]]
                constexpr auto operator()(
                    const std::pair<int, int>& lhs,
                    const std::pair<int, int>& rhs
                ) const noexcept -> bool { return lhs.first < rhs.first; }
            };

            // Counts how many times it's copied and moved.
            struct move_counter {
                int value;

                int* copies;

                int* moves;

                constexpr move_counter(
                    const int value,
                    int* const copies,
                    int* const moves
                ) noexcept : value(value), copies(copies), moves(moves) {}

                constexpr move_counter(
                    const move_counter& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->copies;
                }

                constexpr move_counter(
                    move_counter&& other
                ) noexcept : value(other.value),
                             copies(other.copies),
                             moves(other.moves) {
                    ++*this->moves;
                }

                [[nodiscard]]
                constexpr auto operator<(
                    const move_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns nothing.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().insert_range(
                            std::declval<std::vector<int>&>()
                        )
                    ),
                    void
                >
            );

            // It takes any input range whose elements convert to the tree's
            // element type, including single-pass ones...
            static_assert(
                can_insert_range<collections::btree<int>, std::vector<int>&>
            );

            static_assert(
                can_insert_range<
                    collections::btree<int>,
                    std::ranges::istream_view<int>&
                >
            );

            static_assert(
                can_insert_range<
                    collections::btree<std::string>,
                    std::vector<const char*>&
                >
            );

            // ...but not other ranges, things that aren't ranges, or ranges
            // it could only copy move-only elements out of.
            static_assert(
                !can_insert_range<
                    collections::btree<int>,
                    std::vector<std::string>&
                >
            );

            static_assert(
                !can_insert_range<
                    collections::btree<std::string>,
                    std::vector<std::string_view>&
                >
            );

            static_assert(!can_insert_range<collections::btree<int>, int>);

            static_assert(
                !can_insert_range<
                    collections::btree<std::unique_ptr<int>>,
                    std::vector<std::unique_ptr<int>>&
                >
            );

            // An empty range changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                tree.insert_range(std::views::empty<int>);
                return to_vector(tree) == std::vector{3, 5};
            }());

            // Every element is inserted, in sorted order, alongside what's
            // already there.
            static_assert([] {
                collections::btree<int> tree{2, 9};
                tree.insert_range(distinct_ints);
                return tree.size() == 7 &&
                    to_vector(tree) == std::vector{1, 2, 3, 4, 5, 8, 9} &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 9;
            }());

            // Values repeated in the range, or already in the tree, are
            // stored once. (At compile time, a leaked node for a rejected
            // value would also fail this.)
            static_assert([] {
                collections::btree<int> tree{3, 7};
                tree.insert_range(repeated_ints);
                return tree.size() == 4 &&
                    to_vector(tree) == std::vector{1, 2, 3, 7};
            }());

            // Elements already in the tree are kept, and the first of
            // several equivalent values in the range wins.
            static_assert([] {
                collections::btree<std::pair<int, int>, by_first> tree;
                static_cast<void>(tree.emplace(1, 10));
                const std::array<std::pair<int, int>, 3> values{{
                    {1, 20},
                    {2, 30},
                    {2, 40}
                }};
                tree.insert_range(values);
                return tree.size() == 2 &&
                    tree.begin()->second == 10 &&
                    std::next(tree.begin())->second == 30;
            }());

            // Views and temporary containers both work.
            static_assert([] {
                collections::btree<int> tree;
                tree.insert_range(
                    std::views::iota(0, 10) |
                    std::views::filter([](const int x) {
                        return x % 3 == 0;
                    })
                );
                tree.insert_range(std::vector{4, 1});
                return to_vector(tree) == std::vector{0, 1, 3, 4, 6, 9};
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                auto tree = collections::btree<int, std::greater<int>>(
                    std::greater<int>()
                );
                tree.insert_range(distinct_ints);
                return to_vector(tree) == std::vector{8, 5, 4, 3, 1};
            }());

            // Elements of an lvalue range are copied, and those of an rvalue
            // range moved, each exactly once.
            static_assert([] {
                int copies = 0;
                int moves = 0;
                std::vector<move_counter> values;
                values.emplace_back(2, &copies, &moves);
                values.emplace_back(1, &copies, &moves);
                const int copies_before = copies;
                const int moves_before = moves;

                collections::btree<move_counter> copied;
                copied.insert_range(values);
                const bool copied_once = copies - copies_before == 2 &&
                    moves == moves_before;

                collections::btree<move_counter> moved;
                moved.insert_range(values | std::views::as_rvalue);
                return copied_once &&
                    copies - copies_before == 2 &&
                    moves - moves_before == 2 &&
                    moved.size() == 2;
            }());

            // Elements are converted to the tree's element type.
            static_assert([] {
                collections::btree<std::string> tree;
                const std::array<const char*, 2> values{"pear", "apple"};
                tree.insert_range(values);
                return tree.size() == 2 && tree.minimum()->get() == "apple";
            }());

            // Every node comes from the tree's allocator, and rejected
            // values' nodes are given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >(counting_allocator<int>(&live));
                    tree.insert_range(repeated_ints);
                    if (live != 3) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Strings are copied out of an lvalue range, not moved.
            std::vector<std::string> strings = {"pear", "apple", "fig"};
            collections::btree<std::string> words{"kiwi"};
            words.insert_range(strings);

            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"apple", "fig", "kiwi", "pear"})
            );
            EXPECT_EQ(
                strings,
                (std::vector<std::string>{"pear", "apple", "fig"})
            );

            // Move-only elements are moved out of an rvalue range.
            std::vector<std::unique_ptr<int>> pointers;
            pointers.push_back(std::make_unique<int>(1));
            pointers.push_back(std::make_unique<int>(2));
            collections::btree<std::unique_ptr<int>> owners;
            owners.insert_range(pointers | std::views::as_rvalue);

            EXPECT_EQ(owners.size(), 2);
            EXPECT_EQ(pointers[0], nullptr);
            EXPECT_EQ(pointers[1], nullptr);

            // Single-pass input is read exactly once.
            std::istringstream input("3 1 2 3");
            auto numbers = std::views::istream<int>(input);
            collections::btree<int> tree{2, 4};
            tree.insert_range(numbers);

            EXPECT_EQ(to_vector(tree), (std::vector<int>{1, 2, 3, 4}));

            // If building an element throws partway through, the elements
            // inserted before it stay, and nothing leaks.
            struct picky {
                int value;

                explicit picky(const int value) : value(value) {
                    if (value < 0) {
                        throw std::invalid_argument("negative");
                    }
                }

                [[nodiscard]]
                auto operator<(const picky& other) const noexcept -> bool {
                    return this->value < other.value;
                }
            };

            const std::vector<int> values = {1, 2, -1, 3};
            int picky_live = 0;
            {
                auto picky_tree = collections::btree<
                    picky,
                    std::less<picky>,
                    counting_allocator<picky>
                >(counting_allocator<picky>(&picky_live));

                EXPECT_THROW(
                    picky_tree.insert_range(
                        values | std::views::transform([](const int value) {
                            return picky(value);
                        })
                    ),
                    std::invalid_argument
                );
                EXPECT_EQ(picky_tree.size(), 2);
                EXPECT_EQ(picky_live, 2);
            }
            EXPECT_EQ(picky_live, 0);
        }

        TEST_F(btree_test, methods__erase_const_iterator) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Counts how many times it's destroyed.
            struct destroy_counter {
                int value;

                int* destroyed;

                constexpr destroy_counter(
                    const int value,
                    int* const destroyed
                ) noexcept : value(value), destroyed(destroyed) {}

                constexpr destroy_counter(
                    const destroy_counter&
                ) noexcept = default;

                constexpr ~destroy_counter() noexcept { ++*this->destroyed; }

                [[nodiscard]]
                constexpr auto operator<(
                    const destroy_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns an iterator to the element after the erased one.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().erase(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            // The element goes, and the iterator points at the next one.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto next = tree.erase(std::next(tree.cbegin()));
                return *next == 8 &&
                    next == std::prev(tree.end()) &&
                    tree.size() == 2 &&
                    to_vector(tree) == std::vector{3, 8};
            }());

            // Erasing the last element gives the end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto next = tree.erase(std::prev(tree.cend()));
                return next == tree.end() &&
                    to_vector(tree) == std::vector{3, 5} &&
                    tree.maximum()->get() == 5;
            }());

            // Erasing the only element empties the tree.
            static_assert([] {
                collections::btree<int> tree{5};
                const auto next = tree.erase(tree.cbegin());
                return next == tree.end() &&
                    tree.empty() &&
                    tree.size() == 0 &&
                    tree.begin() == tree.end() &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value();
            }());

            // Every position can be erased in every shape of tree, leaving
            // the rest in order both ways, with the right minimum and
            // maximum.
            static_assert([] {
                for (const auto& order : shapes) {
                    for (int erased = 1; erased <= 7; ++erased) {
                        collections::btree<int> tree(
                            std::begin(order),
                            std::end(order)
                        );
                        const auto next = tree.erase(
                            std::next(tree.cbegin(), erased - 1)
                        );

                        std::vector<int> expected;
                        for (int i = 1; i <= 7; ++i) {
                            if (i != erased) {
                                expected.push_back(i);
                            }
                        }

                        std::vector<int> backwards;
                        for (auto it = tree.end(); it != tree.begin();) {
                            --it;
                            backwards.push_back(*it);
                        }
                        std::ranges::reverse(backwards);

                        const bool next_right = erased == 7
                            ? next == tree.end()
                            : *next == erased + 1;

                        if (!next_right ||
                            to_vector(tree) != expected ||
                            backwards != expected ||
                            tree.size() != 6 ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // Other elements don't move, so iterators to them stay valid.
            static_assert([] {
                for (const auto& order : shapes) {
                    for (int erased = 1; erased <= 7; ++erased) {
                        collections::btree<int> tree(
                            std::begin(order),
                            std::end(order)
                        );
                        std::vector<collections::btree<int>::const_iterator>
                            kept;
                        std::vector<const int*> addresses;
                        for (
                            auto it = tree.cbegin();
                            it != tree.cend();
                            ++it
                        ) {
                            if (*it != erased) {
                                kept.push_back(it);
                                addresses.push_back(&*it);
                            }
                        }

                        static_cast<void>(
                            tree.erase(std::next(tree.cbegin(), erased - 1))
                        );

                        for (std::size_t i = 0; i < kept.size(); ++i) {
                            if (&*kept[i] != addresses[i]) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            }());

            // The returned iterator can be used to erase as it goes.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4, 9, 2};
                for (auto it = tree.cbegin(); it != tree.cend();) {
                    it = *it % 2 == 0 ? tree.erase(it) : std::next(it);
                }
                return to_vector(tree) == std::vector{1, 3, 5, 9};
            }());

            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                for (auto it = tree.cbegin(); it != tree.cend();) {
                    it = tree.erase(it);
                }
                return tree.empty() && !tree.minimum().has_value();
            }());

            // The tree's comparator decides which element comes next.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                const auto next = tree.erase(tree.cbegin());
                return *next == 5 &&
                    to_vector(tree) == std::vector{5, 3} &&
                    tree.minimum()->get() == 5;
            }());

            // Finding the element is already done, so nothing is compared.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> tree(
                    {5, 3, 8, 1, 4},
                    counting_compare{&count}
                );
                count = 0;
                static_cast<void>(tree.erase(std::next(tree.cbegin(), 2)));
                static_cast<void>(tree.erase(tree.cbegin()));
                return count == 0 && to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The element is destroyed and its node given back, one at a
            // time.
            static_assert([] {
                int destroyed = 0;
                collections::btree<destroy_counter> tree;
                static_cast<void>(tree.emplace(2, &destroyed));
                static_cast<void>(tree.emplace(1, &destroyed));
                const int before = destroyed;
                static_cast<void>(tree.erase(tree.cbegin()));
                return destroyed - before == 1 && tree.size() == 1;
            }());

            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >({5, 3, 8}, counting_allocator<int>(&live));
                    static_cast<void>(tree.erase(tree.cbegin()));
                    if (live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // The tree still works afterwards.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                static_cast<void>(tree.erase(std::next(tree.cbegin())));
                static_cast<void>(tree.insert(5));
                static_cast<void>(tree.insert(1));
                return to_vector(tree) == std::vector{1, 3, 5, 8} &&
                    tree.minimum()->get() == 1;
            }());

            // Strings and move-only elements are freed too.
            collections::btree<std::string> words{"pear", "apple", "fig"};
            const auto next = words.erase(words.cbegin());

            EXPECT_EQ(*next, "fig");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"fig", "pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            static_cast<void>(pointers.insert(std::make_unique<int>(1)));
            static_cast<void>(pointers.erase(pointers.cbegin()));

            EXPECT_TRUE(pointers.empty());
        }

        TEST_F(btree_test, methods__erase_iterator) {
            // It returns an iterator to the element after the erased one.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().erase(
                            std::declval<collections::btree<int>::iterator>()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            // A mutable iterator, such as one from `begin()` or `emplace()`,
            // can be passed straight in.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto next = tree.erase(tree.begin());
                const auto [five, inserted] = tree.emplace(6);
                const auto after = tree.erase(five);
                return *next == 5 &&
                    inserted &&
                    *after == 8 &&
                    to_vector(tree) == std::vector{5, 8};
            }());

            // Erasing the last element gives the end, and erasing the only
            // one empties the tree.
            static_assert([] {
                collections::btree<int> tree{5, 3};
                const auto last = tree.erase(std::prev(tree.end()));
                const bool last_right = last == tree.end() &&
                    tree.size() == 1 &&
                    tree.maximum()->get() == 3;
                const auto only = tree.erase(tree.begin());
                return last_right &&
                    only == tree.end() &&
                    tree.empty() &&
                    tree.size() == 0 &&
                    !tree.maximum().has_value();
            }());

            // Every position can be erased in every shape of tree.
            static_assert([] {
                for (const auto& order : shapes) {
                    for (int erased = 1; erased <= 7; ++erased) {
                        collections::btree<int> tree(
                            std::begin(order),
                            std::end(order)
                        );
                        const auto next = tree.erase(
                            std::next(tree.begin(), erased - 1)
                        );

                        std::vector<int> expected;
                        for (int i = 1; i <= 7; ++i) {
                            if (i != erased) {
                                expected.push_back(i);
                            }
                        }

                        const bool next_right = erased == 7
                            ? next == tree.end()
                            : *next == erased + 1;

                        if (!next_right ||
                            to_vector(tree) != expected ||
                            tree.size() != 6 ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // Other iterators stay valid.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                const auto five = std::next(tree.begin(), 4);
                const int* const address = &*five;
                // 4 is the root, with two children.
                static_cast<void>(tree.erase(std::next(tree.begin(), 3)));
                return &*five == address &&
                    *five == 5 &&
                    *std::prev(five) == 3;
            }());

            // The returned iterator can be used to erase as it goes.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                for (auto it = tree.begin(); it != tree.end();) {
                    it = tree.erase(it);
                }
                return tree.empty();
            }());

            // Its node is given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >({5, 3, 8}, counting_allocator<int>(&live));
                    static_cast<void>(tree.erase(tree.begin()));
                    if (live != 2) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Strings work too.
            collections::btree<std::string> words{"pear", "apple", "fig"};
            const auto next = words.erase(std::next(words.begin()));

            EXPECT_EQ(*next, "pear");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"apple", "pear"})
            );
        }

        TEST_F(btree_test, methods__erase_range) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It returns an iterator to the element after the last one
            // erased.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().erase(
                            std::declval<
                                collections::btree<int>::const_iterator
                            >(),
                            std::declval<
                                collections::btree<int>::const_iterator
                            >()
                        )
                    ),
                    collections::btree<int>::iterator
                >
            );

            // An empty range erases nothing, wherever it is, and gives back
            // its end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto at_start = tree.erase(tree.cbegin(), tree.cbegin());
                const auto middle = std::next(tree.cbegin());
                const auto at_middle = tree.erase(middle, middle);
                const auto at_end = tree.erase(tree.cend(), tree.cend());
                return at_start == tree.begin() &&
                    at_middle == middle &&
                    at_end == tree.end() &&
                    to_vector(tree) == std::vector{3, 5, 8};
            }());

            // So does an empty tree.
            static_assert([] {
                collections::btree<int> tree;
                const auto result = tree.erase(tree.cbegin(), tree.cend());
                return result == tree.end() && tree.empty();
            }());

            // The whole tree can be erased, leaving it empty and usable.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                const auto result = tree.erase(tree.cbegin(), tree.cend());
                const bool emptied = result == tree.end() &&
                    tree.empty() &&
                    tree.size() == 0 &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value();
                static_cast<void>(tree.insert(7));
                return emptied && to_vector(tree) == std::vector{7};
            }());

            // Every range can be erased in every shape of tree, leaving the
            // rest in order both ways, with the right minimum and maximum.
            static_assert([] {
                for (const auto& order : shapes) {
                    for (int first = 0; first <= 7; ++first) {
                        for (int last = first; last <= 7; ++last) {
                            collections::btree<int> tree(
                                std::begin(order),
                                std::end(order)
                            );
                            const auto result = tree.erase(
                                std::next(tree.cbegin(), first),
                                std::next(tree.cbegin(), last)
                            );

                            // Positions [first, last) hold values
                            // first + 1 to last.
                            std::vector<int> expected;
                            for (int i = 1; i <= 7; ++i) {
                                if (i <= first || i > last) {
                                    expected.push_back(i);
                                }
                            }

                            std::vector<int> backwards;
                            for (auto it = tree.end(); it != tree.begin();) {
                                --it;
                                backwards.push_back(*it);
                            }
                            std::ranges::reverse(backwards);

                            const bool result_right = last == 7
                                ? result == tree.end()
                                : *result == last + 1;

                            const bool ends_right = expected.empty()
                                ? !tree.minimum().has_value() &&
                                    !tree.maximum().has_value()
                                : tree.minimum()->get() == expected.front() &&
                                    tree.maximum()->get() == expected.back();

                            if (!result_right ||
                                !ends_right ||
                                to_vector(tree) != expected ||
                                backwards != expected ||
                                tree.size() != expected.size()) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            }());

            // Elements outside the range don't move, so iterators to them
            // stay valid.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                const auto one = tree.cbegin();
                const auto seven = std::prev(tree.cend());
                const int* const one_address = &*one;
                const int* const seven_address = &*seven;
                // Erase 2 to 6, which includes the root.
                const auto result = tree.erase(std::next(one), seven);
                return result == seven &&
                    &*one == one_address &&
                    &*seven == seven_address &&
                    std::next(one) == seven &&
                    to_vector(tree) == std::vector{1, 7};
            }());

            // The tree's comparator decides the order, and isn't called.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> tree(
                    {5, 3, 8, 1, 4},
                    counting_compare{&count}
                );
                count = 0;
                const auto result = tree.erase(
                    std::next(tree.cbegin()),
                    std::next(tree.cbegin(), 3)
                );
                return count == 0 &&
                    *result == 5 &&
                    to_vector(tree) == std::vector{1, 5, 8};
            }());

            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8, 1, 4},
                    std::greater<int>()
                );
                const auto result =
                    tree.erase(tree.cbegin(), std::next(tree.cbegin(), 2));
                return *result == 4 &&
                    to_vector(tree) == std::vector{4, 3, 1} &&
                    tree.minimum()->get() == 4;
            }());

            // Exactly the erased elements' nodes are given back.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >({5, 3, 8, 1, 4}, counting_allocator<int>(&live));
                    static_cast<void>(
                        tree.erase(
                            std::next(tree.cbegin()),
                            std::next(tree.cbegin(), 4)
                        )
                    );
                    const bool partial = live == 2;
                    static_cast<void>(tree.erase(tree.cbegin(), tree.cend()));
                    if (!partial || live != 0) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Strings work too.
            collections::btree<std::string> words{
                "pear",
                "apple",
                "fig",
                "kiwi"
            };
            const auto result = words.erase(
                std::next(words.cbegin()),
                std::prev(words.cend())
            );

            EXPECT_EQ(*result, "pear");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"apple", "pear"})
            );
        }

        TEST_F(btree_test, methods__clear) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Counts how many times it's destroyed.
            struct destroy_counter {
                int value;

                int* destroyed;

                constexpr destroy_counter(
                    const int value,
                    int* const destroyed
                ) noexcept : value(value), destroyed(destroyed) {}

                constexpr destroy_counter(
                    const destroy_counter&
                ) noexcept = default;

                constexpr ~destroy_counter() noexcept { ++*this->destroyed; }

                [[nodiscard]]
                constexpr auto operator<(
                    const destroy_counter& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns nothing and never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<collections::btree<int>&>().clear()),
                    void
                >
            );

            static_assert(
                noexcept(std::declval<collections::btree<int>&>().clear())
            );

            // It empties the tree in every way that can be asked.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                tree.clear();
                return tree.empty() &&
                    tree.size() == 0 &&
                    tree.begin() == tree.end() &&
                    tree.rbegin() == tree.rend() &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value() &&
                    to_vector(tree) == std::vector<int>{};
            }());

            // It empties every shape of tree. (At compile time, a node left
            // behind would also fail this.)
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    tree.clear();
                    if (!tree.empty() || tree.begin() != tree.end()) {
                        return false;
                    }
                }
                return true;
            }());

            // Clearing an empty tree, or clearing twice, is fine.
            static_assert([] {
                collections::btree<int> tree;
                tree.clear();
                const bool empty_once = tree.empty();
                static_cast<void>(tree.insert(1));
                tree.clear();
                tree.clear();
                return empty_once && tree.empty();
            }());

            // Every node is given back straight away, not when the tree is
            // destroyed.
            static_assert([] {
                int live = 0;
                {
                    auto tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >({5, 3, 8, 1, 4, 9, 2}, counting_allocator<int>(&live));
                    const bool all_made = live == 7;
                    tree.clear();
                    if (!all_made || live != 0) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Every element is destroyed exactly once.
            static_assert([] {
                int destroyed = 0;
                {
                    collections::btree<destroy_counter> tree;
                    for (const int value : {5, 3, 8, 1, 4}) {
                        static_cast<void>(tree.emplace(value, &destroyed));
                    }
                    destroyed = 0;
                    tree.clear();
                    if (destroyed != 5) {
                        return false;
                    }
                }
                // Nothing is left for the destructor to destroy again.
                return destroyed == 5;
            }());

            // It doesn't need to compare anything.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> tree(
                    {5, 3, 8, 1, 4},
                    counting_compare{&count}
                );
                count = 0;
                tree.clear();
                return count == 0 && tree.empty();
            }());

            // The tree keeps its comparator and allocator, and works as
            // before afterwards.
            static_assert([] {
                collections::btree<int, id_compare, id_allocator<int>> tree(
                    {5, 3, 8},
                    id_compare{42},
                    id_allocator<int>(7)
                );
                tree.clear();
                const bool kept = tree.comp().id == 42 &&
                    tree.get_allocator() == id_allocator<int>(7);
                static_cast<void>(tree.insert(5));
                static_cast<void>(tree.insert(2));
                static_cast<void>(tree.insert(9));
                return kept &&
                    to_vector(tree) == std::vector{2, 5, 9} &&
                    tree.minimum()->get() == 2 &&
                    tree.maximum()->get() == 9 &&
                    *std::prev(tree.end()) == 9;
            }());

            // An end iterator taken before clearing is still the end, and
            // steps back to whatever is largest once the tree is refilled.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto end = tree.end();
                tree.clear();
                const bool still_end = end == tree.end();
                static_cast<void>(tree.insert(4));
                return still_end && *std::prev(end) == 4;
            }());

            // Other trees, even copies, are left alone.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int> copy(tree);
                tree.clear();
                return tree.empty() &&
                    to_vector(copy) == std::vector{3, 5, 8};
            }());

            // Strings and move-only elements are freed too.
            collections::btree<std::string> words{"pear", "apple", "fig"};
            words.clear();

            EXPECT_TRUE(words.empty());
            EXPECT_EQ(words.begin(), words.end());

            collections::btree<std::unique_ptr<int>> pointers;
            static_cast<void>(pointers.insert(std::make_unique<int>(1)));
            static_cast<void>(pointers.insert(std::make_unique<int>(2)));
            pointers.clear();

            EXPECT_TRUE(pointers.empty());

            // It walks the tree without recursion, so even a tree that's one
            // long chain a million nodes deep is cleared without running out
            // of stack, and every node is given back.
            int live = 0;
            {
                auto chain = collections::btree<
                    int,
                    std::less<int>,
                    counting_allocator<int>
                >(counting_allocator<int>(&live));
                for (int i = 0; i < 1'000'000; ++i) {
                    static_cast<void>(chain.emplace_hint(chain.cend(), i));
                }
                ASSERT_EQ(live, 1'000'000);

                chain.clear();

                EXPECT_TRUE(chain.empty());
                EXPECT_EQ(live, 0);
            }
            EXPECT_EQ(live, 0);
        }

        TEST_F(btree_test, methods__swap) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Orders values either way, so a test can tell which comparator
            // a tree ends up with by where new values land.
            struct direction_compare {
                bool descending;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return this->descending ? rhs < lhs : lhs < rhs;
                }
            };

            // A comparator that could throw while being moved, so swapping
            // two of them could throw too.
            struct throwing_move_compare {
                constexpr throwing_move_compare() noexcept = default;

                constexpr throwing_move_compare(
                    const throwing_move_compare&
                ) noexcept(false) = default;

                constexpr throwing_move_compare(
                    throwing_move_compare&&
                ) noexcept(false) = default;

                constexpr auto operator=(
                    const throwing_move_compare&
                ) noexcept(false) -> throwing_move_compare& = default;

                constexpr auto operator=(
                    throwing_move_compare&&
                ) noexcept(false) -> throwing_move_compare& = default;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool { return lhs < rhs; }
            };

            // It returns nothing.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<collections::btree<int>&>().swap(
                            std::declval<collections::btree<int>&>()
                        )
                    ),
                    void
                >
            );

            // It can't throw when the allocators are always equal and the
            // comparators can be swapped without throwing.
            static_assert(
                noexcept(
                    std::declval<collections::btree<int>&>().swap(
                        std::declval<collections::btree<int>&>()
                    )
                )
            );

            static_assert(
                noexcept(
                    std::declval<collections::btree<int, id_compare>&>().swap(
                        std::declval<collections::btree<int, id_compare>&>()
                    )
                )
            );

            // Otherwise it might.
            using id_alloc_tree =
                collections::btree<int, std::less<int>, id_allocator<int>>;

            static_assert(
                !noexcept(
                    std::declval<id_alloc_tree&>().swap(
                        std::declval<id_alloc_tree&>()
                    )
                )
            );

            using propagating_tree = collections::btree<
                int,
                std::less<int>,
                propagating_allocator<int>
            >;

            static_assert(
                !noexcept(
                    std::declval<propagating_tree&>().swap(
                        std::declval<propagating_tree&>()
                    )
                )
            );

            using throwing_tree =
                collections::btree<int, throwing_move_compare>;

            static_assert(
                !noexcept(
                    std::declval<throwing_tree&>().swap(
                        std::declval<throwing_tree&>()
                    )
                )
            );

            // Each tree ends up with the other's elements, size, smallest
            // and largest value.
            static_assert([] {
                collections::btree<int> a{5, 3, 8, 1, 4};
                collections::btree<int> b{20, 10};
                a.swap(b);
                return to_vector(a) == std::vector{10, 20} &&
                    a.size() == 2 &&
                    a.minimum()->get() == 10 &&
                    a.maximum()->get() == 20 &&
                    to_vector(b) == std::vector{1, 3, 4, 5, 8} &&
                    b.size() == 5 &&
                    b.minimum()->get() == 1 &&
                    b.maximum()->get() == 8;
            }());

            // That works in reverse too.
            static_assert([] {
                collections::btree<int> a{5, 3, 8, 1, 4};
                collections::btree<int> b{20, 10};
                a.swap(b);
                return std::vector<int>(a.rbegin(), a.rend()) ==
                        std::vector{20, 10} &&
                    std::vector<int>(b.rbegin(), b.rend()) ==
                        std::vector{8, 5, 4, 3, 1} &&
                    *std::prev(a.end()) == 20 &&
                    *std::prev(b.end()) == 8;
            }());

            // Swapping with an empty tree moves everything across, and the
            // tree left empty is empty in every way that can be asked.
            static_assert([] {
                collections::btree<int> a{5, 3, 8};
                collections::btree<int> b;
                a.swap(b);
                return a.empty() &&
                    a.size() == 0 &&
                    a.begin() == a.end() &&
                    !a.minimum().has_value() &&
                    !a.maximum().has_value() &&
                    to_vector(b) == std::vector{3, 5, 8} &&
                    b.size() == 3 &&
                    b.minimum()->get() == 3 &&
                    b.maximum()->get() == 8;
            }());

            static_assert([] {
                collections::btree<int> a;
                collections::btree<int> b{5, 3, 8};
                a.swap(b);
                return to_vector(a) == std::vector{3, 5, 8} &&
                    a.size() == 3 &&
                    b.empty() &&
                    b.begin() == b.end();
            }());

            // Swapping two empty trees leaves both empty.
            static_assert([] {
                collections::btree<int> a;
                collections::btree<int> b;
                a.swap(b);
                return a.empty() && b.empty() && a.begin() == a.end();
            }());

            // Every shape of tree comes across whole.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> a(
                        std::begin(order),
                        std::end(order)
                    );
                    collections::btree<int> b{100};
                    a.swap(b);
                    if (to_vector(b) != std::vector{1, 2, 3, 4, 5, 6, 7} ||
                        to_vector(a) != std::vector{100}) {
                        return false;
                    }
                }
                return true;
            }());

            // Nodes change hands rather than being copied: each element
            // stays at the same address.
            static_assert([] {
                collections::btree<int> a{5, 3, 8};
                collections::btree<int> b{20};
                const int* const smallest = std::addressof(*a.begin());
                const int* const largest = std::addressof(*a.rbegin());
                const int* const only = std::addressof(*b.begin());
                a.swap(b);
                return std::addressof(*b.begin()) == smallest &&
                    std::addressof(*b.rbegin()) == largest &&
                    std::addressof(*a.begin()) == only;
            }());

            // Nothing is allocated or freed. (At compile time, a node lost
            // along the way would also fail this.)
            static_assert([] {
                int live = 0;
                {
                    using tree = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >;
                    tree a({5, 3, 8, 1}, counting_allocator<int>(&live));
                    tree b({20, 10}, counting_allocator<int>(&live));
                    a.swap(b);
                    if (live != 6) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // It doesn't need to compare anything.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> a(
                    {5, 3, 8},
                    counting_compare{&count}
                );
                collections::btree<int, counting_compare> b(
                    {20, 10},
                    counting_compare{&count}
                );
                count = 0;
                a.swap(b);
                return count == 0;
            }());

            // The comparators are swapped along with the elements.
            static_assert([] {
                collections::btree<int, id_compare> a({5, 3}, id_compare{1});
                collections::btree<int, id_compare> b({9}, id_compare{2});
                a.swap(b);
                return a.comp().id == 2 && b.comp().id == 1;
            }());

            // So values added afterwards are ordered by the comparator that
            // came with the elements.
            static_assert([] {
                collections::btree<int, direction_compare> a(
                    {1, 2, 3},
                    direction_compare{false}
                );
                collections::btree<int, direction_compare> b(
                    {6, 5, 4},
                    direction_compare{true}
                );
                a.swap(b);
                static_cast<void>(a.insert(7));
                static_cast<void>(a.insert(0));
                static_cast<void>(b.insert(7));
                static_cast<void>(b.insert(0));
                return to_vector(a) == std::vector{7, 6, 5, 4, 0} &&
                    a.minimum()->get() == 7 &&
                    a.maximum()->get() == 0 &&
                    to_vector(b) == std::vector{0, 1, 2, 3, 7} &&
                    b.minimum()->get() == 0 &&
                    b.maximum()->get() == 7;
            }());

            // Allocators that follow the elements are swapped too.
            static_assert([] {
                propagating_tree a({5, 3}, propagating_allocator<int>(1));
                propagating_tree b({9}, propagating_allocator<int>(2));
                a.swap(b);
                return a.get_allocator() == propagating_allocator<int>(2) &&
                    b.get_allocator() == propagating_allocator<int>(1) &&
                    to_vector(a) == std::vector{9} &&
                    to_vector(b) == std::vector{3, 5};
            }());

            // Swapping a tree with itself changes nothing.
            static_assert([] {
                collections::btree<int, id_compare> tree(
                    {5, 3, 8, 1, 4},
                    id_compare{42}
                );
                const int* const smallest = std::addressof(*tree.begin());
                tree.swap(tree);
                return to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.size() == 5 &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8 &&
                    tree.comp().id == 42 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            static_assert([] {
                collections::btree<int> tree;
                tree.swap(tree);
                return tree.empty() && tree.begin() == tree.end();
            }());

            // Swapping twice puts everything back.
            static_assert([] {
                collections::btree<int, id_compare> a(
                    {5, 3, 8},
                    id_compare{1}
                );
                collections::btree<int, id_compare> b({20}, id_compare{2});
                a.swap(b);
                b.swap(a);
                return to_vector(a) == std::vector{3, 5, 8} &&
                    a.comp().id == 1 &&
                    to_vector(b) == std::vector{20} &&
                    b.comp().id == 2;
            }());

            // Iterators to elements stay valid, and now walk the other tree
            // through to its end.
            static_assert([] {
                collections::btree<int> a{5, 3, 8};
                collections::btree<int> b{20, 10};
                auto first = a.begin();
                const auto second = std::next(a.begin());
                a.swap(b);
                const bool same = *first == 3 &&
                    *second == 5 &&
                    first == b.begin() &&
                    second == std::next(b.begin());
                std::vector<int> walked;
                for (; first != b.end(); ++first) {
                    walked.push_back(*first);
                }
                return same && walked == std::vector{3, 5, 8};
            }());

            // Both trees work as normal afterwards.
            static_assert([] {
                collections::btree<int> a{5, 3, 8};
                collections::btree<int> b{20, 10};
                a.swap(b);
                static_cast<void>(a.insert(15));
                static_cast<void>(a.insert(30));
                static_cast<void>(b.erase(b.begin()));
                static_cast<void>(b.insert(1));
                return to_vector(a) == std::vector{10, 15, 20, 30} &&
                    a.size() == 4 &&
                    a.maximum()->get() == 30 &&
                    to_vector(b) == std::vector{1, 5, 8} &&
                    b.size() == 3 &&
                    b.minimum()->get() == 1;
            }());

            // Each tree frees what it ends up with. (At compile time, a node
            // freed twice or not at all would also fail this.)
            static_assert([] {
                collections::btree<int> b{20, 10};
                {
                    collections::btree<int> a{5, 3, 8};
                    a.swap(b);
                }
                return to_vector(b) == std::vector{3, 5, 8};
            }());

            // Strings and move-only elements come across too.
            collections::btree<std::string> fruit{"pear", "apple", "fig"};
            collections::btree<std::string> colours{"red", "blue"};
            fruit.swap(colours);

            EXPECT_EQ(
                to_vector(fruit),
                (std::vector<std::string>{"blue", "red"})
            );
            EXPECT_EQ(
                to_vector(colours),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            collections::btree<std::unique_ptr<int>> others;
            static_cast<void>(pointers.insert(std::make_unique<int>(1)));
            const int* const one = pointers.begin()->get();
            pointers.swap(others);

            EXPECT_TRUE(pointers.empty());
            ASSERT_EQ(others.size(), 1);
            EXPECT_EQ(others.begin()->get(), one);
            EXPECT_EQ(**others.begin(), 1);
        }

        TEST_F(btree_test, methods__extract) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // It takes a `const_iterator` and gives back a node handle. A
            // plain `iterator` converts.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_tree&>().extract(
                            std::declval<int_const_iterator>()
                        )
                    ),
                    int_node_type
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_tree&>().extract(
                            std::declval<int_iterator>()
                        )
                    ),
                    int_node_type
                >
            );

            // It can't be called on a `const` tree.
            static_assert(can_extract<int_tree>);

            static_assert(!can_extract<const int_tree>);

            // The handle holds the element, and the tree keeps the rest in
            // order with its size, smallest and largest value up to date.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                auto handle = tree.extract(std::next(tree.cbegin()));
                return !handle.empty() &&
                    static_cast<bool>(handle) &&
                    *handle == 3 &&
                    to_vector(tree) == std::vector{1, 4, 5, 8} &&
                    tree.size() == 4 &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8;
            }());

            // Any element can be taken out of any shape of tree: the root,
            // a leaf, the smallest, the largest, and nodes with one or two
            // children. The rest can still be walked both ways.
            static_assert([] {
                for (const auto& order : shapes) {
                    for (int value = 1; value <= 7; ++value) {
                        collections::btree<int> tree(
                            std::begin(order),
                            std::end(order)
                        );
                        auto position = tree.cbegin();
                        while (*position != value) {
                            ++position;
                        }
                        auto handle = tree.extract(position);

                        std::vector<int> expected;
                        for (int other = 1; other <= 7; ++other) {
                            if (other != value) {
                                expected.push_back(other);
                            }
                        }
                        const std::vector<int> backward(
                            expected.rbegin(),
                            expected.rend()
                        );

                        if (*handle != value ||
                            tree.size() != 6 ||
                            to_vector(tree) != expected ||
                            std::vector<int>(tree.rbegin(), tree.rend()) !=
                                backward ||
                            tree.minimum()->get() != expected.front() ||
                            tree.maximum()->get() != expected.back() ||
                            *std::prev(tree.end()) != expected.back()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // Taking out the smallest and largest elements one at a time
            // keeps the ends right all the way down, and leaves the tree
            // empty in every way that can be asked.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                std::vector<int> taken;
                while (!tree.empty()) {
                    const bool from_front = tree.size() % 2 == 1;
                    auto handle = tree.extract(
                        from_front ? tree.cbegin() : std::prev(tree.cend())
                    );
                    taken.push_back(*handle);
                    if (!tree.empty() &&
                        (tree.minimum()->get() != *tree.begin() ||
                            tree.maximum()->get() != *tree.rbegin())) {
                        return false;
                    }
                }
                return taken == std::vector{1, 7, 2, 6, 3, 5, 4} &&
                    tree.size() == 0 &&
                    tree.begin() == tree.end() &&
                    tree.rbegin() == tree.rend() &&
                    !tree.minimum().has_value() &&
                    !tree.maximum().has_value();
            }());

            // The node changes hands rather than being copied: the element
            // stays at the same address.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto position = std::next(tree.cbegin());
                const int* const address = std::addressof(*position);
                auto handle = tree.extract(position);
                return std::addressof(*handle) == address;
            }());

            // Nothing is allocated or freed until the handle lets go of the
            // node. (At compile time, a node lost or freed twice would also
            // fail this.)
            static_assert([] {
                int live = 0;
                using tree_type = collections::btree<
                    int,
                    std::less<int>,
                    counting_allocator<int>
                >;
                tree_type tree({5, 3, 8}, counting_allocator<int>(&live));
                {
                    auto handle = tree.extract(tree.cbegin());
                    if (live != 3 || tree.size() != 2) {
                        return false;
                    }
                }
                return live == 2;
            }());

            // The handle can outlive the tree it came from, and still frees
            // its node.
            static_assert([] {
                int live = 0;
                using tree_type = collections::btree<
                    int,
                    std::less<int>,
                    counting_allocator<int>
                >;
                tree_type::node_type handle;
                {
                    tree_type tree({5, 3, 8}, counting_allocator<int>(&live));
                    handle = tree.extract(std::next(tree.cbegin()));
                }
                const bool kept = live == 1 && *handle == 5;
                handle = tree_type::node_type();
                return kept && live == 0;
            }());

            // It doesn't need to compare anything.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> tree(
                    {5, 3, 8, 1, 4},
                    counting_compare{&count}
                );
                count = 0;
                auto handle = tree.extract(tree.cbegin());
                return count == 0 && *handle == 1;
            }());

            // Iterators to the other elements stay valid.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                const auto first = tree.begin();
                const auto five = std::next(tree.begin(), 4);
                const auto last = std::prev(tree.end());
                auto handle = tree.extract(std::next(tree.cbegin(), 3));
                std::vector<int> walked;
                for (auto it = first; it != tree.end(); ++it) {
                    walked.push_back(*it);
                }
                return *handle == 4 &&
                    *first == 1 &&
                    *five == 5 &&
                    *last == 7 &&
                    std::prev(five) == std::next(tree.begin(), 2) &&
                    walked == std::vector{1, 2, 3, 5, 6, 7};
            }());

            // The tree keeps its comparator and allocator, and works as
            // before afterwards.
            static_assert([] {
                collections::btree<int, id_compare, id_allocator<int>> tree(
                    {5, 3, 8, 1, 4},
                    id_compare{42},
                    id_allocator<int>(7)
                );
                auto handle = tree.extract(std::next(tree.cbegin(), 2));
                const bool kept = tree.comp().id == 42 &&
                    tree.get_allocator() == id_allocator<int>(7);
                static_cast<void>(tree.insert(6));
                static_cast<void>(tree.insert(0));
                static_cast<void>(tree.erase(std::next(tree.cbegin())));
                return kept &&
                    *handle == 4 &&
                    to_vector(tree) == std::vector{0, 3, 5, 6, 8} &&
                    tree.minimum()->get() == 0 &&
                    tree.maximum()->get() == 8;
            }());

            // The element can be changed while it's out of the tree, then
            // put back where its new value belongs, without making a new
            // node.
            static_assert([] {
                int live = 0;
                using tree_type = collections::btree<
                    int,
                    std::less<int>,
                    counting_allocator<int>
                >;
                tree_type tree({5, 3, 8}, counting_allocator<int>(&live));
                auto handle = tree.extract(tree.cbegin());
                const int* const address = std::addressof(*handle);
                *handle = 10;
                const auto result = tree.insert(std::move(handle));
                return result.inserted &&
                    *result.position == 10 &&
                    std::addressof(*result.position) == address &&
                    handle.empty() &&
                    to_vector(tree) == std::vector{5, 8, 10} &&
                    tree.maximum()->get() == 10 &&
                    live == 3;
            }());

            // It can also be moved into another tree.
            static_assert([] {
                collections::btree<int> source{5, 3, 8};
                collections::btree<int> target{1, 9};
                const auto result = target.insert(
                    source.extract(std::next(source.cbegin()))
                );
                return result.inserted &&
                    to_vector(source) == std::vector{3, 8} &&
                    to_vector(target) == std::vector{1, 5, 9};
            }());

            // Other trees, even copies, are left alone.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int> copy(tree);
                auto handle = tree.extract(tree.cbegin());
                return to_vector(tree) == std::vector{5, 8} &&
                    to_vector(copy) == std::vector{3, 5, 8};
            }());

            // Strings and move-only elements can be taken out too, and moved
            // out of the handle.
            collections::btree<std::string> words{"pear", "apple", "fig"};
            auto word = words.extract(std::next(words.cbegin()));

            EXPECT_EQ(*word, "fig");
            EXPECT_EQ(
                to_vector(words),
                (std::vector<std::string>{"apple", "pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            static_cast<void>(pointers.insert(std::make_unique<int>(1)));
            const int* const one = pointers.begin()->get();
            auto handle = pointers.extract(pointers.cbegin());
            const std::unique_ptr<int> owned = std::move(*handle);

            EXPECT_TRUE(pointers.empty());
            EXPECT_EQ(owned.get(), one);
            EXPECT_EQ(*owned, 1);
        }

        TEST_F(btree_test, methods__merge_lvalue) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Compares values by their remainder, so two trees of the same
            // type can disagree about which values are equivalent.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // Throws when asked to compare 9, once armed.
            struct throwing_compare {
                const bool* armed;

                [[nodiscard]]
                auto operator()(const int lhs, const int rhs) const -> bool {
                    if (*this->armed && (lhs == 9 || rhs == 9)) {
                        throw std::runtime_error("compare");
                    }
                    return lhs < rhs;
                }
            };

            // It returns nothing.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_tree&>().merge(
                            std::declval<int_tree&>()
                        )
                    ),
                    void
                >
            );

            // It needs both trees to be modifiable, with the same element
            // and allocator types.
            static_assert(can_merge<int_tree, int_tree&>);

            static_assert(!can_merge<const int_tree, int_tree&>);

            static_assert(!can_merge<int_tree, const int_tree&>);

            static_assert(!can_merge<int_tree, collections::btree<long>&>);

            static_assert(
                !can_merge<
                    int_tree,
                    collections::btree<
                        int,
                        std::less<int>,
                        id_allocator<int>
                    >&
                >
            );

            // Elements the tree lacks are moved across, and the tree keeps
            // its size, smallest and largest value up to date.
            static_assert([] {
                collections::btree<int> tree{4, 8};
                collections::btree<int> source{2, 6, 10};
                tree.merge(source);
                return to_vector(tree) == std::vector{2, 4, 6, 8, 10} &&
                    tree.size() == 5 &&
                    tree.minimum()->get() == 2 &&
                    tree.maximum()->get() == 10 &&
                    source.empty() &&
                    source.begin() == source.end() &&
                    !source.minimum().has_value() &&
                    !source.maximum().has_value();
            }());

            // Elements with an equivalent value already in the tree stay in
            // the source, which keeps its own size and ends up to date.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                collections::btree<int> source{2, 5, 8, 9, 10};
                tree.merge(source);
                return to_vector(tree) == std::vector{1, 2, 5, 8, 9, 10} &&
                    tree.size() == 6 &&
                    to_vector(source) == std::vector{5, 9} &&
                    source.size() == 2 &&
                    source.minimum()->get() == 5 &&
                    source.maximum()->get() == 9;
            }());

            // Both trees can still be walked either way.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                collections::btree<int> source{2, 5, 8, 9, 10};
                tree.merge(source);
                return std::vector<int>(tree.rbegin(), tree.rend()) ==
                        std::vector{10, 9, 8, 5, 2, 1} &&
                    std::vector<int>(source.rbegin(), source.rend()) ==
                        std::vector{9, 5} &&
                    *std::prev(tree.end()) == 10 &&
                    *std::prev(source.end()) == 9;
            }());

            // Merging into an empty tree moves everything, and merging an
            // empty tree changes nothing.
            static_assert([] {
                collections::btree<int> tree;
                collections::btree<int> source{5, 3, 8};
                tree.merge(source);
                const bool all_moved =
                    to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.minimum()->get() == 3 &&
                    tree.maximum()->get() == 8 &&
                    source.empty();
                tree.merge(source);
                collections::btree<int> empty;
                collections::btree<int> other_empty;
                empty.merge(other_empty);
                return all_moved &&
                    to_vector(tree) == std::vector{3, 5, 8} &&
                    source.empty() &&
                    empty.empty() &&
                    other_empty.empty();
            }());

            // Merging a tree into another with the same elements moves
            // nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                collections::btree<int> source{8, 5, 3};
                tree.merge(source);
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    to_vector(source) == std::vector{3, 5, 8};
            }());

            // Every shape of tree can be merged into, and merged from.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree{2, 4, 6};
                    collections::btree<int> source(
                        std::begin(order),
                        std::end(order)
                    );
                    tree.merge(source);
                    if (to_vector(tree) != std::vector{1, 2, 3, 4, 5, 6, 7} ||
                        to_vector(source) != std::vector{2, 4, 6} ||
                        std::vector<int>(source.rbegin(), source.rend()) !=
                            std::vector{6, 4, 2}) {
                        return false;
                    }

                    collections::btree<int> into(
                        std::begin(order),
                        std::end(order)
                    );
                    collections::btree<int> from{0, 4, 8};
                    into.merge(from);
                    if (to_vector(into) !=
                            std::vector{0, 1, 2, 3, 4, 5, 6, 7, 8} ||
                        into.minimum()->get() != 0 ||
                        into.maximum()->get() != 8 ||
                        to_vector(from) != std::vector{4}) {
                        return false;
                    }
                }
                return true;
            }());

            // Nodes change hands rather than being copied: every element
            // stays at the same address, whichever tree it ends up in.
            static_assert([] {
                collections::btree<int> tree{5};
                collections::btree<int> source{3, 5, 8};
                const int* const three = std::addressof(*source.begin());
                const int* const five =
                    std::addressof(*std::next(source.begin()));
                const int* const eight = std::addressof(*source.rbegin());
                tree.merge(source);
                return std::addressof(*tree.begin()) == three &&
                    std::addressof(*tree.rbegin()) == eight &&
                    std::addressof(*source.begin()) == five;
            }());

            // Nothing is allocated or freed. (At compile time, a node lost
            // or freed twice would also fail this.)
            static_assert([] {
                int live = 0;
                {
                    using tree_type = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >;
                    tree_type tree(
                        {4, 2, 6},
                        counting_allocator<int>(&live)
                    );
                    tree_type source(
                        {1, 2, 3, 7},
                        counting_allocator<int>(&live)
                    );
                    tree.merge(source);
                    if (live != 7 ||
                        tree.size() != 6 ||
                        source.size() != 1) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // Each element costs one search of the tree; the source isn't
            // searched at all.
            static_assert([] {
                int count = 0;
                collections::btree<int, counting_compare> tree(
                    counting_compare{&count}
                );
                collections::btree<int, counting_compare> source(
                    {5, 3, 8},
                    counting_compare{&count}
                );
                count = 0;
                tree.merge(source);
                // 3 goes into the empty tree without comparing, 5 takes two
                // comparisons with 3, and 8 two each with 3 and then 5.
                return count == 6 && to_vector(tree) == std::vector{3, 5, 8};
            }());

            // The tree's own comparator decides what's equivalent, and both
            // trees keep their comparators.
            static_assert([] {
                collections::btree<int, remainder_compare> tree(
                    {11, 22},
                    remainder_compare{10}
                );
                collections::btree<int, remainder_compare> source(
                    {1, 3, 21, 33},
                    remainder_compare{100}
                );
                tree.merge(source);
                return to_vector(tree) == std::vector{11, 22, 3} &&
                    to_vector(source) == std::vector{1, 21, 33} &&
                    tree.comp().divisor == 10 &&
                    source.comp().divisor == 100;
            }());

            // Neither tree's comparator or allocator changes.
            static_assert([] {
                using tree_type =
                    collections::btree<int, id_compare, id_allocator<int>>;
                tree_type tree({1, 3}, id_compare{1}, id_allocator<int>(7));
                tree_type source({2, 3}, id_compare{2}, id_allocator<int>(7));
                tree.merge(source);
                return tree.comp().id == 1 &&
                    source.comp().id == 2 &&
                    tree.get_allocator() == id_allocator<int>(7) &&
                    source.get_allocator() == id_allocator<int>(7) &&
                    to_vector(tree) == std::vector{1, 2, 3} &&
                    to_vector(source) == std::vector{3};
            }());

            // Merging a tree into itself changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                const int* const smallest = std::addressof(*tree.begin());
                tree.merge(tree);
                return to_vector(tree) == std::vector{1, 3, 4, 5, 8} &&
                    tree.size() == 5 &&
                    tree.minimum()->get() == 1 &&
                    tree.maximum()->get() == 8 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            static_assert([] {
                collections::btree<int> tree;
                tree.merge(tree);
                return tree.empty() && tree.begin() == tree.end();
            }());

            // Iterators stay valid. Those to moved elements now walk the
            // tree they were moved into, and those to elements left behind
            // still walk the source.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                collections::btree<int> source{2, 5, 8};
                auto two = source.begin();
                const auto five = std::next(source.begin());
                const auto eight = std::next(source.begin(), 2);
                tree.merge(source);
                const bool same = *two == 2 &&
                    *five == 5 &&
                    *eight == 8 &&
                    five == source.begin() &&
                    std::next(five) == source.end();
                std::vector<int> walked;
                for (; two != tree.end(); ++two) {
                    walked.push_back(*two);
                }
                return same && walked == std::vector{2, 5, 8, 9};
            }());

            // Both trees work as normal afterwards.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                collections::btree<int> source{2, 5, 8};
                tree.merge(source);
                static_cast<void>(tree.insert(0));
                static_cast<void>(tree.erase(std::next(tree.cbegin(), 2)));
                static_cast<void>(source.insert(7));
                static_cast<void>(source.insert(4));
                return to_vector(tree) == std::vector{0, 1, 5, 8, 9} &&
                    tree.minimum()->get() == 0 &&
                    to_vector(source) == std::vector{4, 5, 7} &&
                    source.maximum()->get() == 7;
            }());

            // Each tree frees what it ends up with. (At compile time, a node
            // freed twice or not at all would also fail this.)
            static_assert([] {
                collections::btree<int> tree{4};
                {
                    collections::btree<int> source{2, 4, 6};
                    tree.merge(source);
                }
                return to_vector(tree) == std::vector{2, 4, 6};
            }());

            // If the comparator throws, every element is still in exactly
            // one of the two trees, and both still work.
            bool armed = false;
            int live = 0;
            {
                using tree_type = collections::btree<
                    int,
                    throwing_compare,
                    counting_allocator<int>
                >;
                tree_type tree(
                    {1, 5},
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );
                tree_type source(
                    {2, 9, 12},
                    throwing_compare{&armed},
                    counting_allocator<int>(&live)
                );

                armed = true;
                EXPECT_THROW(tree.merge(source), std::runtime_error);
                armed = false;

                EXPECT_EQ(to_vector(tree), (std::vector{1, 2, 5}));
                EXPECT_EQ(tree.size(), 3);
                EXPECT_EQ(tree.maximum()->get(), 5);
                EXPECT_EQ(to_vector(source), (std::vector{9, 12}));
                EXPECT_EQ(source.size(), 2);
                EXPECT_EQ(source.minimum()->get(), 9);
                EXPECT_EQ(live, 5);

                tree.merge(source);

                EXPECT_EQ(to_vector(tree), (std::vector{1, 2, 5, 9, 12}));
                EXPECT_TRUE(source.empty());
                EXPECT_EQ(live, 5);
            }
            EXPECT_EQ(live, 0);

            // Strings and move-only elements change hands without being
            // copied.
            collections::btree<std::string> fruit{"pear"};
            collections::btree<std::string> more{"apple", "pear", "fig"};
            const std::string* const fig =
                std::addressof(*std::next(more.begin()));
            fruit.merge(more);

            EXPECT_EQ(
                to_vector(fruit),
                (std::vector<std::string>{"apple", "fig", "pear"})
            );
            EXPECT_EQ(to_vector(more), (std::vector<std::string>{"pear"}));
            EXPECT_EQ(std::addressof(*std::next(fruit.begin())), fig);

            collections::btree<std::unique_ptr<int>> pointers;
            collections::btree<std::unique_ptr<int>> others;
            static_cast<void>(others.insert(std::make_unique<int>(1)));
            const int* const one = others.begin()->get();
            pointers.merge(others);

            EXPECT_TRUE(others.empty());
            ASSERT_EQ(pointers.size(), 1);
            EXPECT_EQ(pointers.begin()->get(), one);
            EXPECT_EQ(**pointers.begin(), 1);
        }

        TEST_F(btree_test, methods__merge_rvalue) {
            // It returns nothing, and takes a temporary or a moved tree.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_tree&>().merge(
                            std::declval<int_tree&&>()
                        )
                    ),
                    void
                >
            );

            static_assert(can_merge<int_tree, int_tree&&>);

            static_assert(can_merge<int_tree, int_tree>);

            static_assert(!can_merge<const int_tree, int_tree&&>);

            static_assert(!can_merge<int_tree, collections::btree<long>&&>);

            // A temporary's elements are moved across, and any it can't
            // give up are freed along with it.
            static_assert([] {
                int live = 0;
                {
                    using tree_type = collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >;
                    tree_type tree({4, 8}, counting_allocator<int>(&live));
                    tree.merge(
                        tree_type({2, 4, 6}, counting_allocator<int>(&live))
                    );
                    if (live != 4 ||
                        to_vector(tree) != std::vector{2, 4, 6, 8} ||
                        tree.minimum()->get() != 2 ||
                        tree.maximum()->get() != 8) {
                        return false;
                    }
                }
                return live == 0;
            }());

            // A tree passed with `std::move()` behaves like an lvalue
            // source: it keeps what it couldn't give up, and still works.
            static_assert([] {
                collections::btree<int> tree{1, 5, 9};
                collections::btree<int> source{2, 5, 8, 9};
                const int* const two = std::addressof(*source.begin());
                tree.merge(std::move(source));
                const bool merged =
                    to_vector(tree) == std::vector{1, 2, 5, 8, 9} &&
                    std::addressof(*std::next(tree.begin())) == two &&
                    to_vector(source) == std::vector{5, 9} &&
                    source.size() == 2;
                static_cast<void>(source.insert(3));
                return merged && to_vector(source) == std::vector{3, 5, 9};
            }());

            // Every shape of tree can be merged from.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree{2, 4, 6};
                    tree.merge(
                        collections::btree<int>(
                            std::begin(order),
                            std::end(order)
                        )
                    );
                    if (to_vector(tree) != std::vector{1, 2, 3, 4, 5, 6, 7}) {
                        return false;
                    }
                }
                return true;
            }());

            // Merging a tree into itself changes nothing.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                tree.merge(std::move(tree));
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.size() == 3;
            }());

            // Strings and move-only elements change hands without being
            // copied.
            collections::btree<std::string> fruit{"pear"};
            fruit.merge(collections::btree<std::string>{"apple", "pear"});

            EXPECT_EQ(
                to_vector(fruit),
                (std::vector<std::string>{"apple", "pear"})
            );

            collections::btree<std::unique_ptr<int>> pointers;
            collections::btree<std::unique_ptr<int>> others;
            static_cast<void>(others.insert(std::make_unique<int>(1)));
            const int* const one = others.begin()->get();
            pointers.merge(std::move(others));

            EXPECT_TRUE(others.empty());
            ASSERT_EQ(pointers.size(), 1);
            EXPECT_EQ(pointers.begin()->get(), one);
        }

        TEST_F(btree_test, methods__contains) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Compares values by their remainder, so values that aren't
            // equal can still be equivalent.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // Can be ordered but not compared for equality.
            struct only_less {
                int value;

                [[nodiscard]]
                constexpr auto operator<(
                    const only_less& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // It returns a `bool`, and works on a `const` tree.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().contains(0)),
                    bool
                >
            );

            // It finds every element of every shape of tree, and nothing
            // smaller, larger, or in between.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree;
                    for (const int value : order) {
                        static_cast<void>(tree.insert(value * 2));
                    }
                    for (int value = -1; value <= 15; ++value) {
                        const bool expected =
                            value >= 2 && value <= 14 && value % 2 == 0;
                        if (tree.contains(value) != expected) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // An empty tree contains nothing.
            static_assert([] {
                const collections::btree<int> tree;
                return !tree.contains(0) && !tree.contains(1);
            }());

            // It keeps up as elements come and go.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const bool before = tree.contains(4);
                static_cast<void>(tree.insert(4));
                const bool inserted = tree.contains(4);
                static_cast<void>(tree.erase(tree.cbegin()));
                const bool erased = !tree.contains(3) && tree.contains(4);
                auto handle = tree.extract(std::prev(tree.cend()));
                const bool extracted = !tree.contains(8) && *handle == 8;
                tree.clear();
                return !before &&
                    inserted &&
                    erased &&
                    extracted &&
                    !tree.contains(4) &&
                    !tree.contains(5);
            }());

            // It asks the comparator, so a value is found when it's
            // equivalent to an element, even if it isn't equal to one.
            static_assert([] {
                const collections::btree<int, remainder_compare> tree(
                    {11, 22},
                    remainder_compare{10}
                );
                return tree.contains(11) &&
                    tree.contains(1) &&
                    tree.contains(31) &&
                    tree.contains(2) &&
                    !tree.contains(3) &&
                    !tree.contains(10);
            }());

            // It works with whatever order the comparator gives.
            static_assert([] {
                const collections::btree<int, std::greater<int>> tree{
                    5,
                    3,
                    8
                };
                return tree.contains(3) &&
                    tree.contains(5) &&
                    tree.contains(8) &&
                    !tree.contains(4) &&
                    !tree.contains(9);
            }());

            // Elements don't need `operator==`.
            static_assert([] {
                const collections::btree<only_less> tree{{5}, {3}, {8}};
                return tree.contains({3}) && !tree.contains({4});
            }());

            // It follows one path down the tree instead of visiting every
            // element: in a balanced tree of seven, no lookup takes more
            // than two comparisons at each of the three levels.
            static_assert([] {
                int count = 0;
                const collections::btree<int, counting_compare> tree(
                    std::begin(shapes[2]),
                    std::end(shapes[2]),
                    counting_compare{&count}
                );
                for (int value = 0; value <= 8; ++value) {
                    count = 0;
                    const bool found = tree.contains(value);
                    if (found != (value >= 1 && value <= 7) ||
                        count == 0 ||
                        count > 6) {
                        return false;
                    }
                }
                return true;
            }());

            // It leaves the tree as it was.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const smallest = std::addressof(*tree.begin());
                for (int value = 0; value <= 9; ++value) {
                    static_cast<void>(tree.contains(value));
                }
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.size() == 3 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            // Strings are found by value.
            const collections::btree<std::string> fruit{
                "pear",
                "apple",
                "fig"
            };

            EXPECT_TRUE(fruit.contains("apple"));
            EXPECT_TRUE(fruit.contains(std::string("fi") + "g"));
            EXPECT_FALSE(fruit.contains("grape"));
            EXPECT_FALSE(fruit.contains(""));
            EXPECT_FALSE(fruit.contains("Apple"));
        }

        TEST_F(btree_test, methods__find) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Compares values by their remainder, so values that aren't
            // equal can still be equivalent.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // Can be ordered but not compared for equality.
            struct only_less {
                int value;

                [[nodiscard]]
                constexpr auto operator<(
                    const only_less& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // A tree gives an `iterator`, and a `const` tree a
            // `const_iterator`. Neither can throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().find(0)),
                    int_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().find(0)),
                    int_const_iterator
                >
            );

            static_assert(noexcept(std::declval<int_tree&>().find(0)));

            static_assert(noexcept(std::declval<const int_tree&>().find(0)));

            // It finds every element of every shape of tree, from a
            // modifiable tree or a `const` one, and the iterator it gives
            // points at the element itself and walks on from there.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    const collections::btree<int>& view = tree;
                    auto expected = tree.begin();
                    for (int value = 1; value <= 7; ++value, ++expected) {
                        const auto found = tree.find(value);
                        const auto found_const = view.find(value);
                        if (found != expected ||
                            found_const != expected ||
                            *found != value ||
                            std::addressof(*found) !=
                                std::addressof(*expected) ||
                            std::addressof(*found_const) !=
                                std::addressof(*expected) ||
                            std::distance(found, tree.end()) != 8 - value) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // Anything that isn't there gives `end()`: smaller, larger, or
            // in between.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree;
                    for (const int value : order) {
                        static_cast<void>(tree.insert(value * 2));
                    }
                    const collections::btree<int>& view = tree;
                    for (int value = -1; value <= 15; ++value) {
                        if (value >= 2 && value <= 14 && value % 2 == 0) {
                            continue;
                        }
                        if (tree.find(value) != tree.end() ||
                            view.find(value) != view.end()) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // That `end()` belongs to the tree, so it steps back to the
            // largest element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int>& view = tree;
                return *std::prev(tree.find(4)) == 8 &&
                    *std::prev(view.find(4)) == 8;
            }());

            // An empty tree gives `end()` too.
            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int>& view = tree;
                return tree.find(0) == tree.end() &&
                    tree.find(0) == tree.begin() &&
                    view.find(0) == view.end();
            }());

            // It asks the comparator, so it finds the element a value is
            // equivalent to, even if they aren't equal.
            static_assert([] {
                const collections::btree<int, remainder_compare> tree(
                    {11, 22},
                    remainder_compare{10}
                );
                return *tree.find(1) == 11 &&
                    *tree.find(31) == 11 &&
                    *tree.find(2) == 22 &&
                    tree.find(22) == std::next(tree.begin()) &&
                    tree.find(3) == tree.end() &&
                    tree.find(10) == tree.end();
            }());

            // It works with whatever order the comparator gives, and with
            // elements that have no `operator==`.
            static_assert([] {
                const collections::btree<int, std::greater<int>> tree{
                    5,
                    3,
                    8
                };
                return tree.find(8) == tree.begin() &&
                    tree.find(3) == std::prev(tree.end()) &&
                    tree.find(4) == tree.end();
            }());

            static_assert([] {
                const collections::btree<only_less> tree{{5}, {3}, {8}};
                return tree.find({5})->value == 5 &&
                    tree.find({8}) == std::prev(tree.end()) &&
                    tree.find({4}) == tree.end();
            }());

            // It follows one path down the tree instead of visiting every
            // element, whether or not the value is there: in a balanced tree
            // of seven, no lookup takes more than two comparisons at each of
            // the three levels.
            static_assert([] {
                int count = 0;
                const collections::btree<int, counting_compare> tree(
                    std::begin(shapes[2]),
                    std::end(shapes[2]),
                    counting_compare{&count}
                );
                for (int value = 0; value <= 8; ++value) {
                    count = 0;
                    const bool found = tree.find(value) != tree.end();
                    if (found != (value >= 1 && value <= 7) ||
                        count == 0 ||
                        count > 6) {
                        return false;
                    }
                }
                return true;
            }());

            // It keeps up as elements come and go, and the iterator it gives
            // can be used to change the tree.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                const bool before = tree.find(6) != tree.end();
                static_cast<void>(tree.insert(6));
                const bool inserted = *tree.find(6) == 6;
                static_cast<void>(tree.erase(tree.find(3)));
                auto handle = tree.extract(tree.find(8));
                return !before &&
                    inserted &&
                    tree.find(3) == tree.end() &&
                    tree.find(8) == tree.end() &&
                    *handle == 8 &&
                    to_vector(tree) == std::vector{1, 4, 5, 6} &&
                    tree.maximum()->get() == 6;
            }());

            // It leaves the tree as it was.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const smallest = std::addressof(*tree.begin());
                for (int value = 0; value <= 9; ++value) {
                    static_cast<void>(tree.find(value));
                }
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.size() == 3 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            // Strings are found by value.
            const collections::btree<std::string> fruit{
                "pear",
                "apple",
                "fig"
            };

            ASSERT_NE(fruit.find("fig"), fruit.end());
            EXPECT_EQ(*fruit.find("fig"), "fig");
            EXPECT_EQ(fruit.find("apple"), fruit.begin());
            EXPECT_EQ(fruit.find("grape"), fruit.end());
            EXPECT_EQ(fruit.find("Fig"), fruit.end());
            EXPECT_EQ(fruit.find(""), fruit.end());
        }

        TEST_F(btree_test, methods__lower_bound) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Compares values by their remainder, so values that aren't
            // equal can still be equivalent.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // Can be ordered but not compared for equality.
            struct only_less {
                int value;

                [[nodiscard]]
                constexpr auto operator<(
                    const only_less& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // A tree gives an `iterator`, and a `const` tree a
            // `const_iterator`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().lower_bound(0)),
                    int_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().lower_bound(0)),
                    int_const_iterator
                >
            );

            // In every shape of tree, from a modifiable tree or a `const`
            // one, it gives the first element not less than the value: the
            // element itself when it's there, the next one up when it isn't,
            // and `end()` when nothing is big enough. The answers match
            // `std::lower_bound()` over the same elements in order.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree;
                    for (const int value : order) {
                        static_cast<void>(tree.insert(value * 2));
                    }
                    const collections::btree<int>& view = tree;
                    const std::vector<int> sorted = to_vector(tree);
                    for (int value = -1; value <= 16; ++value) {
                        const auto offset = std::lower_bound(
                            sorted.begin(),
                            sorted.end(),
                            value
                        ) - sorted.begin();
                        const auto expected = std::next(tree.begin(), offset);
                        if (tree.lower_bound(value) != expected ||
                            view.lower_bound(value) != expected) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // When the value is there, the iterator points at that element
            // itself.
            static_assert([] {
                collections::btree<int> tree{8, 4, 12, 2, 6, 10, 14};
                const int* const six =
                    std::addressof(*std::next(tree.begin(), 2));
                return std::addressof(*tree.lower_bound(6)) == six &&
                    *tree.lower_bound(8) == 8 &&
                    *tree.lower_bound(5) == 6 &&
                    *tree.lower_bound(7) == 8 &&
                    tree.lower_bound(0) == tree.begin() &&
                    tree.lower_bound(15) == tree.end();
            }());

            // The `end()` it gives belongs to the tree, so it steps back to
            // the largest element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int>& view = tree;
                return *std::prev(tree.lower_bound(9)) == 8 &&
                    *std::prev(view.lower_bound(9)) == 8;
            }());

            // An empty tree gives `end()`.
            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int>& view = tree;
                return tree.lower_bound(0) == tree.end() &&
                    view.lower_bound(0) == view.end();
            }());

            // It goes by the comparator's order and its idea of equivalence,
            // not by `<` and `==`.
            static_assert([] {
                const collections::btree<int, std::greater<int>> tree{
                    8,
                    5,
                    3
                };
                return *tree.lower_bound(9) == 8 &&
                    *tree.lower_bound(6) == 5 &&
                    *tree.lower_bound(5) == 5 &&
                    *tree.lower_bound(3) == 3 &&
                    tree.lower_bound(2) == tree.end();
            }());

            static_assert([] {
                const collections::btree<int, remainder_compare> tree(
                    {11, 22, 35},
                    remainder_compare{10}
                );
                return *tree.lower_bound(1) == 11 &&
                    *tree.lower_bound(21) == 11 &&
                    *tree.lower_bound(3) == 35 &&
                    *tree.lower_bound(0) == 11 &&
                    tree.lower_bound(6) == tree.end();
            }());

            // Elements don't need `operator==`.
            static_assert([] {
                const collections::btree<only_less> tree{{5}, {3}, {8}};
                return tree.lower_bound({5})->value == 5 &&
                    tree.lower_bound({4})->value == 5 &&
                    tree.lower_bound({9}) == tree.end();
            }());

            // It follows one path down the tree instead of visiting every
            // element: in a balanced tree of seven, every lookup takes one
            // comparison at each of the three levels.
            static_assert([] {
                int count = 0;
                const collections::btree<int, counting_compare> tree(
                    std::begin(shapes[2]),
                    std::end(shapes[2]),
                    counting_compare{&count}
                );
                for (int value = 0; value <= 8; ++value) {
                    count = 0;
                    const auto found = tree.lower_bound(value);
                    const bool expected_end = value > 7;
                    if ((found == tree.end()) != expected_end ||
                        (!expected_end && *found != std::max(value, 1)) ||
                        count != 3) {
                        return false;
                    }
                }
                return true;
            }());

            // Two of them mark out a range of values, which can be erased.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                const auto first = tree.lower_bound(3);
                const auto last = tree.lower_bound(6);
                const bool range = std::vector<int>(first, last) ==
                    std::vector{3, 4, 5};
                static_cast<void>(tree.erase(first, last));
                return range &&
                    to_vector(tree) == std::vector{1, 2, 6, 7} &&
                    *tree.lower_bound(3) == 6;
            }());

            // It keeps up as elements come and go.
            static_assert([] {
                collections::btree<int> tree{2, 8};
                const bool before = *tree.lower_bound(5) == 8;
                static_cast<void>(tree.insert(5));
                const bool inserted = *tree.lower_bound(5) == 5;
                static_cast<void>(tree.erase(tree.find(8)));
                static_cast<void>(tree.erase(tree.find(5)));
                return before &&
                    inserted &&
                    tree.lower_bound(5) == tree.end();
            }());

            // It leaves the tree as it was.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const smallest = std::addressof(*tree.begin());
                for (int value = 0; value <= 9; ++value) {
                    static_cast<void>(tree.lower_bound(value));
                }
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.size() == 3 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            // Strings are compared by value.
            const collections::btree<std::string> fruit{
                "pear",
                "apple",
                "fig"
            };

            EXPECT_EQ(*fruit.lower_bound("fig"), "fig");
            EXPECT_EQ(*fruit.lower_bound("b"), "fig");
            EXPECT_EQ(*fruit.lower_bound(""), "apple");
            EXPECT_EQ(fruit.lower_bound("q"), fruit.end());
        }

        TEST_F(btree_test, methods__upper_bound) {
            // Counts how many times the tree compares two values.
            struct counting_compare {
                int* count;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    ++*this->count;
                    return lhs < rhs;
                }
            };

            // Compares values by their remainder, so values that aren't
            // equal can still be equivalent.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // Can be ordered but not compared for equality.
            struct only_less {
                int value;

                [[nodiscard]]
                constexpr auto operator<(
                    const only_less& other
                ) const noexcept -> bool { return this->value < other.value; }
            };

            // A tree gives an `iterator`, and a `const` tree a
            // `const_iterator`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().upper_bound(0)),
                    int_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().upper_bound(0)),
                    int_const_iterator
                >
            );

            // In every shape of tree, from a modifiable tree or a `const`
            // one, it gives the first element greater than the value, or
            // `end()` when nothing is. The answers match
            // `std::upper_bound()` over the same elements in order.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree;
                    for (const int value : order) {
                        static_cast<void>(tree.insert(value * 2));
                    }
                    const collections::btree<int>& view = tree;
                    const std::vector<int> sorted = to_vector(tree);
                    for (int value = -1; value <= 16; ++value) {
                        const auto offset = std::upper_bound(
                            sorted.begin(),
                            sorted.end(),
                            value
                        ) - sorted.begin();
                        const auto expected = std::next(tree.begin(), offset);
                        if (tree.upper_bound(value) != expected ||
                            view.upper_bound(value) != expected) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // It skips past an element equal to the value, even when the
            // next one up is far away in the tree.
            static_assert([] {
                collections::btree<int> tree{8, 4, 12, 2, 6, 10, 14};
                return *tree.upper_bound(8) == 10 &&
                    *tree.upper_bound(6) == 8 &&
                    *tree.upper_bound(5) == 6 &&
                    *tree.upper_bound(7) == 8 &&
                    *tree.upper_bound(0) == 2 &&
                    tree.upper_bound(14) == tree.end();
            }());

            // Together with `lower_bound()` it brackets the elements
            // equivalent to a value: one element when the value is there,
            // none when it isn't.
            static_assert([] {
                collections::btree<int> tree{8, 4, 12, 2, 6, 10, 14};
                for (int value = 0; value <= 16; ++value) {
                    const auto first = tree.lower_bound(value);
                    const auto last = tree.upper_bound(value);
                    const auto count = std::distance(first, last);
                    if (count != (tree.contains(value) ? 1 : 0)) {
                        return false;
                    }
                }
                return true;
            }());

            // The `end()` it gives belongs to the tree, so it steps back to
            // the largest element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int>& view = tree;
                return *std::prev(tree.upper_bound(8)) == 8 &&
                    *std::prev(view.upper_bound(8)) == 8;
            }());

            // An empty tree gives `end()`.
            static_assert([] {
                collections::btree<int> tree;
                const collections::btree<int>& view = tree;
                return tree.upper_bound(0) == tree.end() &&
                    view.upper_bound(0) == view.end();
            }());

            // It goes by the comparator's order and its idea of equivalence,
            // not by `<` and `==`.
            static_assert([] {
                const collections::btree<int, std::greater<int>> tree{
                    8,
                    5,
                    3
                };
                return *tree.upper_bound(9) == 8 &&
                    *tree.upper_bound(8) == 5 &&
                    *tree.upper_bound(6) == 5 &&
                    *tree.upper_bound(5) == 3 &&
                    tree.upper_bound(3) == tree.end();
            }());

            static_assert([] {
                const collections::btree<int, remainder_compare> tree(
                    {11, 22, 35},
                    remainder_compare{10}
                );
                return *tree.upper_bound(1) == 22 &&
                    *tree.upper_bound(21) == 22 &&
                    *tree.upper_bound(3) == 35 &&
                    *tree.upper_bound(0) == 11 &&
                    tree.upper_bound(5) == tree.end();
            }());

            // Elements don't need `operator==`.
            static_assert([] {
                const collections::btree<only_less> tree{{5}, {3}, {8}};
                return tree.upper_bound({5})->value == 8 &&
                    tree.upper_bound({4})->value == 5 &&
                    tree.upper_bound({8}) == tree.end();
            }());

            // It follows one path down the tree instead of visiting every
            // element: in a balanced tree of seven, every lookup takes one
            // comparison at each of the three levels.
            static_assert([] {
                int count = 0;
                const collections::btree<int, counting_compare> tree(
                    std::begin(shapes[2]),
                    std::end(shapes[2]),
                    counting_compare{&count}
                );
                for (int value = 0; value <= 8; ++value) {
                    count = 0;
                    const auto found = tree.upper_bound(value);
                    const bool expected_end = value >= 7;
                    if ((found == tree.end()) != expected_end ||
                        (!expected_end && *found != value + 1) ||
                        count != 3) {
                        return false;
                    }
                }
                return true;
            }());

            // It keeps up as elements come and go.
            static_assert([] {
                collections::btree<int> tree{2, 8};
                const bool before = *tree.upper_bound(5) == 8;
                static_cast<void>(tree.insert(6));
                const bool inserted = *tree.upper_bound(5) == 6;
                static_cast<void>(tree.erase(tree.find(6)));
                static_cast<void>(tree.erase(tree.find(8)));
                return before &&
                    inserted &&
                    tree.upper_bound(5) == tree.end();
            }());

            // It leaves the tree as it was.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int* const smallest = std::addressof(*tree.begin());
                for (int value = 0; value <= 9; ++value) {
                    static_cast<void>(tree.upper_bound(value));
                }
                return to_vector(tree) == std::vector{3, 5, 8} &&
                    tree.size() == 3 &&
                    std::addressof(*tree.begin()) == smallest;
            }());

            // Strings are compared by value.
            const collections::btree<std::string> fruit{
                "pear",
                "apple",
                "fig"
            };

            EXPECT_EQ(*fruit.upper_bound("fig"), "pear");
            EXPECT_EQ(*fruit.upper_bound("apple"), "fig");
            EXPECT_EQ(*fruit.upper_bound(""), "apple");
            EXPECT_EQ(fruit.upper_bound("pear"), fruit.end());
        }

        TEST_F(btree_test, methods__comp) {
            // Compares values by their remainder, so a test can tell which
            // comparator a tree holds by how it orders values.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // It gives a copy of the comparator, and works on a `const`
            // tree.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().comp()),
                    std::less<int>
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<
                            const collections::btree<int, id_compare>&
                        >().comp()
                    ),
                    id_compare
                >
            );

            // A tree made without one holds a default-made comparator.
            static_assert([] {
                const collections::btree<int, id_compare> empty;
                const collections::btree<int, id_compare> filled{5, 3, 8};
                return empty.comp() == id_compare() &&
                    filled.comp() == id_compare();
            }());

            // Every constructor that takes a comparator keeps it.
            static_assert([] {
                using tree_type =
                    collections::btree<int, id_compare, id_allocator<int>>;
                const std::vector<int> values{5, 3, 8};
                const tree_type plain(id_compare{1});
                const tree_type with_allocator(
                    id_compare{2},
                    id_allocator<int>(7)
                );
                const tree_type from_iterators(
                    values.begin(),
                    values.end(),
                    id_compare{3}
                );
                const tree_type from_list({5, 3, 8}, id_compare{4});
                const tree_type from_range(
                    std::from_range,
                    values,
                    id_compare{5}
                );
                return plain.comp().id == 1 &&
                    with_allocator.comp().id == 2 &&
                    from_iterators.comp().id == 3 &&
                    from_list.comp().id == 4 &&
                    from_range.comp().id == 5;
            }());

            // Copies, moves, assignments and swaps carry the comparator
            // along with the elements.
            static_assert([] {
                using tree_type = collections::btree<int, id_compare>;
                tree_type original({5, 3}, id_compare{1});
                const tree_type copy(original);
                tree_type assigned({9}, id_compare{2});
                assigned = original;
                tree_type moved_from({7}, id_compare{3});
                const tree_type moved(std::move(moved_from));
                tree_type move_assigned({9}, id_compare{4});
                move_assigned = tree_type({1}, id_compare{5});
                tree_type left({1}, id_compare{6});
                tree_type right({2}, id_compare{7});
                left.swap(right);
                return copy.comp().id == 1 &&
                    assigned.comp().id == 1 &&
                    moved.comp().id == 3 &&
                    move_assigned.comp().id == 5 &&
                    left.comp().id == 7 &&
                    right.comp().id == 6;
            }());

            // It stays the same as elements come and go.
            static_assert([] {
                collections::btree<int, id_compare> tree(
                    {5, 3},
                    id_compare{42}
                );
                static_cast<void>(tree.insert(8));
                static_cast<void>(tree.erase(tree.begin()));
                auto handle = tree.extract(tree.begin());
                tree.clear();
                return tree.comp().id == 42 && *handle == 5;
            }());

            // What it gives is a copy: changing it doesn't change the tree.
            static_assert([] {
                const collections::btree<int, id_compare> tree(
                    {5, 3},
                    id_compare{42}
                );
                id_compare copy = tree.comp();
                copy.id = 7;
                return tree.comp().id == 42;
            }());

            // It orders values the same way the tree does, so the elements
            // come out sorted by it.
            static_assert([] {
                const collections::btree<int, std::greater<int>> tree{
                    5,
                    3,
                    8
                };
                const auto compare = tree.comp();
                const std::vector<int> sorted = to_vector(tree);
                return compare(8, 5) &&
                    !compare(5, 8) &&
                    std::is_sorted(sorted.begin(), sorted.end(), compare);
            }());

            static_assert([] {
                const collections::btree<int, remainder_compare> tree(
                    {11, 22, 35},
                    remainder_compare{10}
                );
                const auto compare = tree.comp();
                const std::vector<int> sorted = to_vector(tree);
                return compare.divisor == 10 &&
                    !compare(1, 11) &&
                    !compare(11, 1) &&
                    std::is_sorted(sorted.begin(), sorted.end(), compare);
            }());

            // It works the same way for a tree of strings.
            const collections::btree<std::string, std::greater<>> fruit{
                "pear",
                "apple",
                "fig"
            };
            const auto compare = fruit.comp();
            const std::vector<std::string> sorted = to_vector(fruit);

            EXPECT_TRUE(compare(std::string("pear"), std::string("fig")));
            EXPECT_FALSE(compare(std::string("apple"), std::string("fig")));
            EXPECT_TRUE(std::is_sorted(sorted.begin(), sorted.end(), compare));
        }

        TEST_F(btree_test, methods__minimum) {
            // Compares values by their remainder, so the smallest element
            // isn't the smallest number.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // It gives an optional read-only reference, works on a `const`
            // tree, and can't throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().minimum()),
                    std::optional<std::reference_wrapper<const int>>
                >
            );

            static_assert(noexcept(std::declval<const int_tree&>().minimum()));

            // An empty tree has no smallest element.
            static_assert([] {
                const collections::btree<int> tree;
                return !tree.minimum().has_value();
            }());

            // In every shape of tree it refers to the first element itself.
            static_assert([] {
                for (const auto& order : shapes) {
                    const collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    const auto smallest = tree.minimum();
                    if (!smallest.has_value() ||
                        smallest->get() != 1 ||
                        std::addressof(smallest->get()) !=
                            std::addressof(*tree.begin())) {
                        return false;
                    }
                }
                return true;
            }());

            // A tree of one element has it as its smallest.
            static_assert([] {
                const collections::btree<int> tree{4};
                return tree.minimum()->get() == 4 &&
                    std::addressof(tree.minimum()->get()) ==
                        std::addressof(*tree.begin());
            }());

            // It keeps up as elements are added, whichever way they are
            // added.
            static_assert([] {
                collections::btree<int> tree{5};
                static_cast<void>(tree.insert(8));
                const bool larger = tree.minimum()->get() == 5;
                static_cast<void>(tree.insert(3));
                const bool smaller = tree.minimum()->get() == 3;
                static_cast<void>(tree.insert(3));
                const bool repeated = tree.minimum()->get() == 3;
                static_cast<void>(tree.emplace_hint(tree.cbegin(), 2));
                const bool hinted = tree.minimum()->get() == 2;
                collections::btree<int> other{1};
                static_cast<void>(tree.insert(other.extract(other.cbegin())));
                const bool handle = tree.minimum()->get() == 1;
                collections::btree<int> merged{0, 9};
                tree.merge(merged);
                return larger &&
                    smaller &&
                    repeated &&
                    hinted &&
                    handle &&
                    tree.minimum()->get() == 0 &&
                    std::addressof(tree.minimum()->get()) ==
                        std::addressof(*tree.begin());
            }());

            // It keeps up as elements are taken away, all the way down to
            // an empty tree.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                for (int expected = 1; expected <= 7; ++expected) {
                    if (tree.minimum()->get() != expected) {
                        return false;
                    }
                    static_cast<void>(tree.erase(tree.begin()));
                }
                return !tree.minimum().has_value();
            }());

            static_assert([] {
                collections::btree<int> tree{4, 2, 6};
                static_cast<void>(tree.erase(std::prev(tree.end())));
                const bool largest_gone = tree.minimum()->get() == 2;
                auto handle = tree.extract(tree.begin());
                const bool extracted = tree.minimum()->get() == 4;
                tree.clear();
                return largest_gone &&
                    extracted &&
                    *handle == 2 &&
                    !tree.minimum().has_value();
            }());

            // Copies, moves and swaps bring their smallest element along.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int> copy(tree);
                collections::btree<int> other{20, 10};
                tree.swap(other);
                const collections::btree<int> moved(std::move(other));
                return copy.minimum()->get() == 3 &&
                    tree.minimum()->get() == 10 &&
                    moved.minimum()->get() == 3 &&
                    std::addressof(copy.minimum()->get()) ==
                        std::addressof(*copy.begin());
            }());

            // "Smallest" means first in the comparator's order.
            static_assert([] {
                const collections::btree<int, std::greater<int>> descending{
                    5,
                    3,
                    8
                };
                const collections::btree<int, remainder_compare> remainders(
                    {19, 22, 35},
                    remainder_compare{10}
                );
                return descending.minimum()->get() == 8 &&
                    remainders.minimum()->get() == 22;
            }());

            // Strings work the same way.
            collections::btree<std::string> fruit{"pear", "apple", "fig"};

            ASSERT_TRUE(fruit.minimum().has_value());
            EXPECT_EQ(fruit.minimum()->get(), "apple");

            fruit.clear();

            EXPECT_FALSE(fruit.minimum().has_value());
        }

        TEST_F(btree_test, methods__maximum) {
            // Compares values by their remainder, so the largest element
            // isn't the largest number.
            struct remainder_compare {
                int divisor;

                [[nodiscard]]
                constexpr auto operator()(
                    const int lhs,
                    const int rhs
                ) const noexcept -> bool {
                    return lhs % this->divisor < rhs % this->divisor;
                }
            };

            // It gives an optional read-only reference, works on a `const`
            // tree, and can't throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().maximum()),
                    std::optional<std::reference_wrapper<const int>>
                >
            );

            static_assert(noexcept(std::declval<const int_tree&>().maximum()));

            // An empty tree has no largest element.
            static_assert([] {
                const collections::btree<int> tree;
                return !tree.maximum().has_value();
            }());

            // In every shape of tree it refers to the last element itself.
            static_assert([] {
                for (const auto& order : shapes) {
                    const collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    const auto largest = tree.maximum();
                    if (!largest.has_value() ||
                        largest->get() != 7 ||
                        std::addressof(largest->get()) !=
                            std::addressof(*tree.rbegin())) {
                        return false;
                    }
                }
                return true;
            }());

            // A tree of one element has it as its largest, the same as its
            // smallest.
            static_assert([] {
                const collections::btree<int> tree{4};
                return tree.maximum()->get() == 4 &&
                    std::addressof(tree.maximum()->get()) ==
                        std::addressof(tree.minimum()->get());
            }());

            // It keeps up as elements are added, whichever way they are
            // added.
            static_assert([] {
                collections::btree<int> tree{5};
                static_cast<void>(tree.insert(3));
                const bool smaller = tree.maximum()->get() == 5;
                static_cast<void>(tree.insert(8));
                const bool larger = tree.maximum()->get() == 8;
                static_cast<void>(tree.insert(8));
                const bool repeated = tree.maximum()->get() == 8;
                static_cast<void>(tree.emplace_hint(tree.cend(), 9));
                const bool hinted = tree.maximum()->get() == 9;
                collections::btree<int> other{10};
                static_cast<void>(tree.insert(other.extract(other.cbegin())));
                const bool handle = tree.maximum()->get() == 10;
                collections::btree<int> merged{0, 11};
                tree.merge(merged);
                return smaller &&
                    larger &&
                    repeated &&
                    hinted &&
                    handle &&
                    tree.maximum()->get() == 11 &&
                    std::addressof(tree.maximum()->get()) ==
                        std::addressof(*tree.rbegin());
            }());

            // It keeps up as elements are taken away, all the way down to
            // an empty tree.
            static_assert([] {
                collections::btree<int> tree{4, 2, 6, 1, 3, 5, 7};
                for (int expected = 7; expected >= 1; --expected) {
                    if (tree.maximum()->get() != expected) {
                        return false;
                    }
                    static_cast<void>(tree.erase(std::prev(tree.end())));
                }
                return !tree.maximum().has_value();
            }());

            static_assert([] {
                collections::btree<int> tree{4, 2, 6};
                static_cast<void>(tree.erase(tree.begin()));
                const bool smallest_gone = tree.maximum()->get() == 6;
                auto handle = tree.extract(std::prev(tree.end()));
                const bool extracted = tree.maximum()->get() == 4;
                tree.clear();
                return smallest_gone &&
                    extracted &&
                    *handle == 6 &&
                    !tree.maximum().has_value();
            }());

            // Copies, moves and swaps bring their largest element along.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const collections::btree<int> copy(tree);
                collections::btree<int> other{20, 10};
                tree.swap(other);
                const collections::btree<int> moved(std::move(other));
                return copy.maximum()->get() == 8 &&
                    tree.maximum()->get() == 20 &&
                    moved.maximum()->get() == 8 &&
                    std::addressof(copy.maximum()->get()) ==
                        std::addressof(*copy.rbegin());
            }());

            // "Largest" means last in the comparator's order.
            static_assert([] {
                const collections::btree<int, std::greater<int>> descending{
                    5,
                    3,
                    8
                };
                const collections::btree<int, remainder_compare> remainders(
                    {19, 22, 35},
                    remainder_compare{10}
                );
                return descending.maximum()->get() == 3 &&
                    remainders.maximum()->get() == 19;
            }());

            // Strings work the same way.
            collections::btree<std::string> fruit{"pear", "apple", "fig"};

            ASSERT_TRUE(fruit.maximum().has_value());
            EXPECT_EQ(fruit.maximum()->get(), "pear");

            fruit.clear();

            EXPECT_FALSE(fruit.maximum().has_value());
        }

        TEST_F(btree_test, methods__begin) {
            // A tree gives a mutable kind of iterator, and a `const` tree a
            // read-only one. Neither call can throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().begin()),
                    int_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().begin()),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().begin())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().begin())
            );

            // In an empty tree, it's the end.
            static_assert([] {
                int_tree tree;
                const int_tree& view = tree;
                return tree.begin() == tree.end() &&
                    view.begin() == view.end() &&
                    !tree.begin().has_value();
            }());

            // Otherwise it points at the smallest element, the same one
            // `minimum()` gives, whichever way the tree is viewed.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return *tree.begin() == 3 &&
                    &*tree.begin() == &tree.minimum()->get() &&
                    &*view.begin() == &*tree.begin() &&
                    tree.begin() == int_iterator(tree);
            }());

            // Walking from it to the end visits every element in order,
            // whatever shape the tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    const int_tree& view = tree;
                    std::vector<int> seen;
                    for (auto it = tree.begin(); it != tree.end(); ++it) {
                        seen.push_back(*it);
                    }
                    std::vector<int> seen_const;
                    for (auto it = view.begin(); it != view.end(); ++it) {
                        seen_const.push_back(*it);
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7} ||
                        seen_const != seen) {
                        return false;
                    }
                }
                return true;
            }());

            // It follows the smallest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(3));
                const bool after_smaller = *tree.begin() == 3;
                static_cast<void>(tree.insert(8));
                const bool after_larger = *tree.begin() == 3;
                static_cast<void>(tree.erase(tree.begin()));
                const bool after_erase = *tree.begin() == 5;
                tree.clear();
                return after_smaller &&
                    after_larger &&
                    after_erase &&
                    tree.begin() == tree.end();
            }());

            // The tree's comparator decides which element comes first.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                return *tree.begin() == 8;
            }());

            // Strings work too.
            collections::btree<std::string> words{"pear", "apple", "fig"};

            EXPECT_EQ(*words.begin(), "apple");
            EXPECT_EQ(*std::as_const(words).begin(), "apple");
        }

        TEST_F(btree_test, methods__cbegin) {
            // It always gives a read-only iterator, even on a tree that
            // isn't `const`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().cbegin()),
                    int_const_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().cbegin()),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().cbegin())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().cbegin())
            );

            // It points where `begin()` does.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return tree.cbegin() == tree.begin() &&
                    tree.cbegin() == view.begin() &&
                    *tree.cbegin() == 3 &&
                    &*tree.cbegin() == &tree.minimum()->get();
            }());

            // In an empty tree, it's the end.
            static_assert([] {
                const int_tree tree;
                return tree.cbegin() == tree.cend();
            }());

            // Walking from it to the end visits every element in order,
            // whatever shape the tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    std::vector<int> seen;
                    for (auto it = tree.cbegin(); it != tree.cend(); ++it) {
                        seen.push_back(*it);
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7}) {
                        return false;
                    }
                }
                return true;
            }());

            // It follows the smallest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(3));
                const bool after_insert = *tree.cbegin() == 3;
                static_cast<void>(tree.erase(tree.cbegin()));
                return after_insert && *tree.cbegin() == 5;
            }());

            SUCCEED();
        }

        TEST_F(btree_test, methods__end) {
            // A tree gives a mutable kind of iterator, and a `const` tree a
            // read-only one. Neither call can throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().end()),
                    int_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().end()),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().end())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().end())
            );

            // It doesn't point at an element.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return !tree.end().has_value() &&
                    !view.end().has_value() &&
                    tree.end() == view.end();
            }());

            // It's one past the last element: walking there from the start
            // takes as many steps as the tree has elements, and stepping
            // back from it gives the largest element.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    const int_tree& view = tree;
                    auto last = tree.end();
                    --last;
                    auto const_last = view.end();
                    --const_last;
                    if (std::distance(tree.begin(), tree.end()) != 7 ||
                        *last != 7 ||
                        &*last != &tree.maximum()->get() ||
                        &*const_last != &*last ||
                        std::next(last) != tree.end()) {
                        return false;
                    }
                }
                return true;
            }());

            // In an empty tree, it's also the start.
            static_assert([] {
                int_tree tree;
                const int_tree& view = tree;
                return tree.end() == tree.begin() &&
                    view.end() == view.begin();
            }());

            // It stays the end as the tree changes, and steps back to
            // whatever the largest element is by then.
            static_assert([] {
                int_tree tree{5};
                const auto end = tree.end();
                static_cast<void>(tree.insert(9));
                static_cast<void>(tree.insert(1));
                const bool still_end = end == tree.end();
                auto last = end;
                --last;
                return still_end && *last == 9;
            }());

            // The tree's comparator decides which element is last.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                auto last = tree.end();
                --last;
                return *last == 3;
            }());

            // Strings work too.
            collections::btree<std::string> words{"pear", "apple", "fig"};

            EXPECT_EQ(*std::prev(words.end()), "pear");
            EXPECT_EQ(std::distance(words.begin(), words.end()), 3);
        }

        TEST_F(btree_test, methods__cend) {
            // It always gives a read-only iterator, even on a tree that
            // isn't `const`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().cend()),
                    int_const_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().cend()),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().cend())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().cend())
            );

            // It's the same position as `end()`.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return tree.cend() == tree.end() &&
                    tree.cend() == view.end() &&
                    !tree.cend().has_value();
            }());

            // Stepping back from it gives the largest element, in every
            // shape of tree.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    auto last = tree.cend();
                    --last;
                    if (*last != 7 ||
                        &*last != &tree.maximum()->get() ||
                        std::distance(tree.cbegin(), tree.cend()) != 7) {
                        return false;
                    }
                }
                return true;
            }());

            // In an empty tree, it's also the start.
            static_assert([] {
                const int_tree tree;
                return tree.cend() == tree.cbegin();
            }());

            SUCCEED();
        }

        TEST_F(btree_test, methods__rbegin) {
            // A tree gives a mutable kind of iterator, and a `const` tree a
            // read-only one. Neither call can throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().rbegin()),
                    int_tree::reverse_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().rbegin()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().rbegin())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().rbegin())
            );

            // In an empty tree, it's the reverse end.
            static_assert([] {
                int_tree tree;
                return tree.rbegin() == tree.rend();
            }());

            // Otherwise it points at the largest element: it wraps the
            // forward end, and steps back from there.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const auto first = tree.rbegin();
                return first != tree.rend() &&
                    *first == 8 &&
                    &*first == &tree.maximum()->get() &&
                    first.base() == tree.end();
            }());

            // Walking from it to the reverse end visits every element in
            // reverse order, whatever shape the tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    std::vector<int> seen;
                    for (auto it = tree.rbegin(); it != tree.rend(); ++it) {
                        seen.push_back(*it);
                    }
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1}) {
                        return false;
                    }
                }
                return true;
            }());

            // It follows the largest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(9));
                const bool after_insert = *tree.rbegin() == 9;
                static_cast<void>(tree.erase(std::prev(tree.end())));
                return after_insert && *tree.rbegin() == 5;
            }());

            // The tree's comparator decides where the reverse walk starts.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                return *tree.rbegin() == 3;
            }());

            // A `const` tree's reverse start is read-only, and the same
            // position.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return view.rbegin().base() == view.end() &&
                    &*view.rbegin() == &*tree.rbegin();
            }());

            // Strings work too.
            collections::btree<std::string> words{"pear", "apple", "fig"};

            EXPECT_EQ(
                std::vector<std::string>(words.rbegin(), words.rend()),
                (std::vector<std::string>{"pear", "fig", "apple"})
            );
        }

        TEST_F(btree_test, methods__crbegin) {
            // It always gives a read-only iterator, even on a tree that
            // isn't `const`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().crbegin()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().crbegin()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().crbegin())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().crbegin())
            );

            // In an empty tree, it's the reverse end.
            static_assert([] {
                int_tree tree;
                return tree.crbegin() == tree.crend();
            }());

            // Otherwise it points at the largest element: it wraps the
            // forward end, and steps back from there.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const auto first = tree.crbegin();
                return first != tree.crend() &&
                    *first == 8 &&
                    &*first == &tree.maximum()->get() &&
                    first.base() == tree.cend();
            }());

            // Walking from it to the reverse end visits every element in
            // reverse order, whatever shape the tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    std::vector<int> seen;
                    for (auto it = tree.crbegin(); it != tree.crend(); ++it) {
                        seen.push_back(*it);
                    }
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1}) {
                        return false;
                    }
                }
                return true;
            }());

            // It follows the largest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(9));
                const bool after_insert = *tree.crbegin() == 9;
                static_cast<void>(tree.erase(std::prev(tree.end())));
                return after_insert && *tree.crbegin() == 5;
            }());

            // The tree's comparator decides where the reverse walk starts.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                return *tree.crbegin() == 3;
            }());

            // It's the same position as `rbegin()`.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return tree.crbegin() == view.rbegin() &&
                    &*tree.crbegin() == &*tree.rbegin();
            }());

            // Strings work too.
            collections::btree<std::string> words{"pear", "apple", "fig"};

            EXPECT_EQ(
                std::vector<std::string>(words.crbegin(), words.crend()),
                (std::vector<std::string>{"pear", "fig", "apple"})
            );
        }

        TEST_F(btree_test, methods__rend) {
            // A tree gives a mutable kind of iterator, and a `const` tree a
            // read-only one. Neither call can throw.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().rend()),
                    int_tree::reverse_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().rend()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().rend())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().rend())
            );

            // It wraps the forward start, so it's one past the smallest
            // element: stepping back from it gives that element.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    const auto last = std::prev(tree.rend());
                    if (tree.rend().base() != tree.begin() ||
                        *last != 1 ||
                        &*last != &tree.minimum()->get() ||
                        std::distance(tree.rbegin(), tree.rend()) != 7) {
                        return false;
                    }
                }
                return true;
            }());

            // In an empty tree, it's also the reverse start.
            static_assert([] {
                int_tree tree;
                return tree.rend() == tree.rbegin();
            }());

            // It follows the smallest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(1));
                const bool after_insert = *std::prev(tree.rend()) == 1;
                static_cast<void>(tree.erase(tree.begin()));
                return after_insert && *std::prev(tree.rend()) == 5;
            }());

            // A `const` tree's reverse end is the same position.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return view.rend().base() == tree.begin() &&
                    std::distance(view.rbegin(), view.rend()) == 3;
            }());

            SUCCEED();
        }

        TEST_F(btree_test, methods__crend) {
            // It always gives a read-only iterator, even on a tree that
            // isn't `const`.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_tree&>().crend()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_tree&>().crend()),
                    int_tree::const_reverse_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_tree&>().crend())
            );

            static_assert(
                noexcept(std::declval<const int_tree&>().crend())
            );

            // It wraps the forward start, so it's one past the smallest
            // element: stepping back from it gives that element.
            static_assert([] {
                for (const auto& order : shapes) {
                    int_tree tree(std::begin(order), std::end(order));
                    const auto last = std::prev(tree.crend());
                    if (tree.crend().base() != tree.begin() ||
                        *last != 1 ||
                        &*last != &tree.minimum()->get() ||
                        std::distance(tree.crbegin(), tree.crend()) != 7) {
                        return false;
                    }
                }
                return true;
            }());

            // In an empty tree, it's also the reverse start.
            static_assert([] {
                int_tree tree;
                return tree.crend() == tree.crbegin();
            }());

            // It follows the smallest element as the tree changes.
            static_assert([] {
                int_tree tree{5};
                static_cast<void>(tree.insert(1));
                const bool after_insert = *std::prev(tree.crend()) == 1;
                static_cast<void>(tree.erase(tree.begin()));
                return after_insert && *std::prev(tree.crend()) == 5;
            }());

            // It's the same position as `rend()`.
            static_assert([] {
                int_tree tree{5, 3, 8};
                const int_tree& view = tree;
                return tree.crend() == view.rend() &&
                    tree.crend().base() == tree.cbegin();
            }());

            SUCCEED();
        }

    } // namespace btree

    // ── iterator Tests ──────────────────────────────────────────────────────
    namespace iterator {
        // ── Trait Tests ─────────────────────────────────────────────────────
        TEST_F(iterator_test, traits) {
            // It's a bidirectional iterator, by its tags and by the C++20
            // concepts, but not a random-access one.
            static_assert(
                std::is_same_v<
                    int_iterator::iterator_category,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::is_same_v<
                    int_iterator::iterator_concept,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::is_same_v<
                    std::iterator_traits<
                        int_iterator
                    >::iterator_category,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::bidirectional_iterator<int_iterator>
            );

            static_assert(
                std::bidirectional_iterator<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                !std::random_access_iterator<int_iterator>
            );

            // Its member types match the tree's.
            static_assert(
                std::is_same_v<
                    int_iterator::value_type,
                    collections::btree<int>::value_type
                >
            );

            static_assert(
                std::is_same_v<
                    int_iterator::difference_type,
                    collections::btree<int>::difference_type
                >
            );

            static_assert(
                std::is_same_v<
                    int_iterator::size_type,
                    collections::btree<int>::size_type
                >
            );

            // Elements are read-only through it, as with `std::set`, so
            // something like `*tree.begin() = 100;` doesn't compile and
            // can't break the tree's ordering.
            static_assert(
                std::is_same_v<int_iterator::reference, const int&>
            );

            static_assert(
                std::is_same_v<int_iterator::pointer, const int*>
            );

            static_assert(
                std::is_same_v<
                    std::iter_reference_t<int_iterator>,
                    const int&
                >
            );

            static_assert(
                !std::is_assignable_v<
                    decltype(*std::declval<const int_iterator&>()),
                    int
                >
            );

            static_assert(
                !std::indirectly_writable<int_iterator, int>
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_iterator&>().value()
                    ),
                    std::optional<std::reference_wrapper<const int>>
                >
            );

            // That holds for class types too: only their `const` members
            // can be used.
            static_assert(
                std::is_same_v<
                    collections::btree<std::string>::iterator::reference,
                    const std::string&
                >
            );

            static_assert(
                !std::is_assignable_v<
                    std::iter_reference_t<
                        collections::btree<std::string>::iterator
                    >,
                    std::string
                >
            );

            // A tree is a bidirectional range of these iterators, so the
            // standard algorithms and views work on it.
            static_assert(
                std::is_same_v<
                    std::ranges::iterator_t<int_tree>,
                    int_iterator
                >
            );

            static_assert(std::ranges::bidirectional_range<int_tree>);

            static_assert(std::ranges::common_range<int_tree>);

            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                const auto found = std::ranges::find(tree, 4);
                return found != tree.end() &&
                    *found == 4 &&
                    std::ranges::distance(tree) == 5 &&
                    std::ranges::equal(
                        tree | std::views::reverse,
                        std::vector{8, 5, 4, 3, 1}
                    );
            }());

            SUCCEED();
        }

        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(iterator_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_nothrow_default_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                    int_iterator
                >
            );

            // It doesn't point at an element...
            static_assert(!int_iterator().has_value());

            static_assert(
                !int_iterator().value().has_value()
            );

            // ...and two of them compare equal.
            static_assert(
                int_iterator() ==
                int_iterator()
            );

            SUCCEED();
        }

        TEST_F(iterator_test, constructors__btree) {
            static_assert(
                std::is_nothrow_constructible_v<
                    int_iterator,
                    int_tree&
                >
            );

            // A `const` tree only hands out `const_iterator`s, so it can't be
            // used to make an `iterator`.
            static_assert(
                !std::is_constructible_v<int_iterator, const int_tree&>
            );

            // It's `explicit`, so a tree doesn't silently become an
            // iterator.
            static_assert(
                !std::is_convertible_v<
                    int_tree&,
                    int_iterator
                >
            );

            // It points at the smallest element, like `begin()`.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int_iterator it(tree);
                return it == tree.begin() && *it == 3;
            }());

            // For an empty tree, it's the end.
            static_assert([] {
                collections::btree<int> tree;
                const int_iterator it(tree);
                return it == tree.end() && !it.has_value();
            }());

            // The tree's comparator decides which element comes first.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                const auto it = decltype(tree)::iterator(tree);
                return *it == 8;
            }());

            // It can walk the whole tree, and step back from the end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                int_iterator it(tree);
                std::vector<int> seen;
                for (; it != tree.end(); ++it) {
                    seen.push_back(*it);
                }
                --it;
                return seen == std::vector{3, 5, 8} && *it == 8;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, constructors__copy) {
            static_assert(
                std::is_copy_constructible_v<int_iterator>
            );

            static_assert(
                std::is_nothrow_copy_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_constructible_v<
                    collections::btree<std::string>::iterator
                >
            );

            // A copy points at the same element...
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto original = std::next(tree.begin());
                const int_iterator copy(original);
                return copy == original && &*copy == &*original;
            }());

            // ...but moves independently of the original.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto original = tree.begin();
                int_iterator copy(original);
                ++copy;
                return *original == 3 && *copy == 5;
            }());

            // A copy of the end can still step back to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto end = tree.end();
                int_iterator copy(end);
                --copy;
                return *copy == 8;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, constructors__move) {
            static_assert(
                std::is_move_constructible_v<int_iterator>
            );

            static_assert(
                std::is_nothrow_move_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    collections::btree<std::string>::iterator
                >
            );

            // The new iterator points where the old one did.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto original = std::next(tree.begin());
                const int* const address = &*original;
                const int_iterator moved(
                    std::move(original)
                );
                return &*moved == address;
            }());

            // A moved end can still step back to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto end = tree.end();
                int_iterator moved(std::move(end));
                --moved;
                return *moved == 8;
            }());

            SUCCEED();
        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(iterator_test, destructor) {
            static_assert(
                std::is_destructible_v<int_iterator>
            );

            static_assert(
                std::is_destructible_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    int_iterator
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
                std::is_copy_assignable_v<int_iterator>
            );

            static_assert(
                std::is_copy_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_nothrow_copy_assignable_v<
                    int_iterator
                >
            );

            // Assignment returns a reference to the iterator assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_iterator&>() =
                        std::declval<const int_iterator&>()
                    ),
                    int_iterator&
                >
            );

            // The iterator then points where the other one does.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.begin();
                const auto last = std::prev(tree.end());
                it = last;
                return it == last && *it == 8;
            }());

            // It can be pointed into another tree, and steps back from that
            // tree's end.
            static_assert([] {
                collections::btree<int> first{1, 2};
                collections::btree<int> second{8, 9};
                auto it = first.begin();
                const auto end = second.end();
                it = end;
                --it;
                return *it == 9;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__move_assign) {
            static_assert(
                std::is_move_assignable_v<int_iterator>
            );

            static_assert(
                std::is_move_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    int_iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<std::string>::iterator
                >
            );

            static_assert(
                std::is_nothrow_move_assignable_v<
                    int_iterator
                >
            );

            // Assignment returns a reference to the iterator assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_iterator&>() =
                        std::declval<int_iterator&&>()
                    ),
                    int_iterator&
                >
            );

            // The iterator then points where the other one did.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.begin();
                auto last = std::prev(tree.end());
                it = std::move(last);
                return *it == 8;
            }());

            // It can be pointed into another tree, and steps back from that
            // tree's end.
            static_assert([] {
                collections::btree<int> first{1, 2};
                collections::btree<int> second{8, 9};
                auto it = first.begin();
                it = second.end();
                --it;
                return *it == 9;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__equality) {
            // `==` and `!=` give `bool` and never throw.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_iterator&>() ==
                        std::declval<const int_iterator&>()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_iterator&>() ==
                    std::declval<const int_iterator&>()
                )
            );

            static_assert(
                std::equality_comparable<int_iterator>
            );

            // Iterators at the same position are equal, however they got
            // there; at different positions, they aren't.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                return tree.begin() == tree.begin() &&
                    std::next(tree.begin(), 2) == std::prev(tree.end()) &&
                    tree.begin() != std::next(tree.begin()) &&
                    !(tree.begin() == tree.end()) &&
                    tree.end() == tree.end() &&
                    !(tree.end() != tree.end());
            }());

            // The start equals the end exactly when the tree is empty.
            static_assert([] {
                collections::btree<int> tree;
                const bool equal_when_empty = tree.begin() == tree.end();
                static_cast<void>(tree.emplace(1));
                return equal_when_empty && tree.begin() != tree.end();
            }());

            // Equal values in different trees are different positions.
            static_assert([] {
                collections::btree<int> first{1};
                collections::btree<int> second{1};
                return first.begin() != second.begin();
            }());

            // It compares with the other kind of iterator, either way
            // round.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                return tree.begin() == tree.cbegin() &&
                    tree.cbegin() == tree.begin() &&
                    tree.begin() != tree.cend() &&
                    tree.cend() != tree.begin();
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__dereference) {
            // It gives the iterator's `reference` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        *std::declval<const int_iterator&>()
                    ),
                    int_iterator::reference
                >
            );

            static_assert(
                noexcept(
                    *std::declval<const int_iterator&>()
                )
            );

            // It gives each element in place in the tree, not a copy.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto it = tree.begin();
                const auto last = std::prev(tree.end());
                return *it == 3 &&
                    &*it == &*it &&
                    &*it == &tree.minimum()->get() &&
                    *std::next(it) == 5 &&
                    *last == 8 &&
                    &*last == &tree.maximum()->get();
            }());

            // Strings work too.
            const collections::btree<std::string> words{"pear", "apple"};

            EXPECT_EQ(*words.begin(), "apple");
            EXPECT_EQ(*std::next(words.begin()), "pear");
        }

        TEST_F(iterator_test, operators__arrow) {
            // It gives the iterator's `pointer` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_iterator&>()
                            .operator->()
                    ),
                    int_iterator::pointer
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_iterator&>()
                        .operator->()
                )
            );

            // It points at the element, so its members can be reached.
            static_assert([] {
                collections::btree<std::pair<int, int>> tree{
                    {2, 20},
                    {1, 10}
                };
                const auto it = tree.begin();
                return it->first == 1 &&
                    it->second == 10 &&
                    it.operator->() == &*it &&
                    std::next(it)->second == 20;
            }());

            // Strings work too.
            const collections::btree<std::string> words{"pear", "apple"};

            EXPECT_EQ(words.begin()->size(), 5);
        }

        TEST_F(iterator_test, operators__pre_increment) {
            // It returns the iterator itself and never throws.
            static_assert(
                std::is_same_v<
                    decltype(++std::declval<int_iterator&>()),
                    int_iterator&
                >
            );

            static_assert(
                noexcept(++std::declval<int_iterator&>())
            );

            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.begin();
                auto& result = ++it;
                return &result == &it && *it == 5;
            }());

            // It visits every element in sorted order, whatever shape the
            // tree is, and then reaches the end.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = tree.begin();
                    for (int i = 0; i < 7; ++i) {
                        seen.push_back(*it);
                        ++it;
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7} ||
                        it != tree.end() ||
                        it.has_value()) {
                        return false;
                    }
                }
                return true;
            }());

            // A larger tree, built in a scrambled order, is walked in full.
            static_assert([] {
                collections::btree<int> tree;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once.
                    static_cast<void>(tree.emplace((i * 37) % 100));
                }
                int expected = 0;
                for (auto it = tree.begin(); it != tree.end(); ++it) {
                    if (*it != expected) {
                        return false;
                    }
                    ++expected;
                }
                return expected == 100;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                auto it = tree.begin();
                const int first = *it;
                ++it;
                const int second = *it;
                ++it;
                return first == 8 && second == 5 && *it == 3;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__post_increment) {
            // It returns a copy of the old position and never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_iterator&>()++),
                    int_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_iterator&>()++)
            );

            // The copy is where the iterator was; the iterator moves on.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.begin();
                const auto old = it++;
                return old == tree.begin() && *old == 3 && *it == 5;
            }());

            // From the last element, it moves to the end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = std::prev(tree.end());
                const auto old = it++;
                return *old == 8 && it == tree.end();
            }());

            // It visits every element in sorted order, whatever shape the
            // tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    for (auto it = tree.begin(); it != tree.end();) {
                        seen.push_back(*it++);
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7}) {
                        return false;
                    }
                }
                return true;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__pre_decrement) {
            // It returns the iterator itself and never throws.
            static_assert(
                std::is_same_v<
                    decltype(--std::declval<int_iterator&>()),
                    int_iterator&
                >
            );

            static_assert(
                noexcept(--std::declval<int_iterator&>())
            );

            // Stepping back from the end gives the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.end();
                auto& result = --it;
                return &result == &it && *it == 8;
            }());

            // It visits every element in reverse order, whatever shape the
            // tree is, and stops at the start.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = tree.end();
                    for (int i = 0; i < 7; ++i) {
                        --it;
                        seen.push_back(*it);
                    }
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1} ||
                        it != tree.begin()) {
                        return false;
                    }
                }
                return true;
            }());

            // Stepping forward and back returns to the same element, at
            // every position in every shape.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    for (auto it = tree.begin(); it != tree.end(); ++it) {
                        auto copy = it;
                        ++copy;
                        --copy;
                        if (copy != it) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                auto it = tree.end();
                --it;
                return *it == 3;
            }());

            // The end steps back to the tree's current last element, even
            // one added after the iterator was made.
            static_assert([] {
                collections::btree<int> tree{5};
                auto end = tree.end();
                static_cast<void>(tree.emplace(9));
                --end;
                return *end == 9;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, operators__post_decrement) {
            // It returns a copy of the old position and never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_iterator&>()--),
                    int_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_iterator&>()--)
            );

            // The copy is where the iterator was; the iterator moves back.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = std::next(tree.begin());
                const auto old = it--;
                return *old == 5 && *it == 3;
            }());

            // From the end, it moves to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.end();
                const auto old = it--;
                return old == tree.end() && *it == 8;
            }());

            // It visits every element in reverse order, whatever shape the
            // tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = std::prev(tree.end());
                    for (int i = 0; i < 6; ++i) {
                        seen.push_back(*it--);
                    }
                    seen.push_back(*it);
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1} ||
                        it != tree.begin()) {
                        return false;
                    }
                }
                return true;
            }());

            SUCCEED();
        }

        // ── Method Tests ────────────────────────────────────────────────────
        TEST_F(iterator_test, methods__value) {
            // It returns an optional reference to the element and never
            // throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_iterator&>()
                            .value()
                    ),
                    std::optional<
                        std::reference_wrapper<
                            std::remove_reference_t<
                                int_iterator::reference
                            >
                        >
                    >
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_iterator&>()
                        .value()
                )
            );

            // A default-constructed iterator and the end have no value.
            static_assert(
                !int_iterator().value().has_value()
            );

            static_assert([] {
                collections::btree<int> tree{5};
                return !tree.end().value().has_value();
            }());

            // Otherwise it refers to the element itself, not a copy.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto it = std::next(tree.begin());
                const auto value = it.value();
                return value.has_value() &&
                    value->get() == 5 &&
                    &value->get() == &*it;
            }());

            SUCCEED();
        }

        TEST_F(iterator_test, methods__has_value) {
            // It returns `bool` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_iterator&>()
                            .has_value()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_iterator&>()
                        .has_value()
                )
            );

            // A default-constructed iterator, the end, and the start of an
            // empty tree have no value.
            static_assert(!int_iterator().has_value());

            static_assert([] {
                collections::btree<int> tree;
                return !tree.begin().has_value() && !tree.end().has_value();
            }());

            // Every element has one; stepping past the last loses it and
            // stepping back regains it.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                bool every_element = true;
                for (auto it = tree.begin(); it != tree.end(); ++it) {
                    every_element = every_element && it.has_value();
                }
                auto it = std::prev(tree.end());
                ++it;
                const bool past_last = it.has_value();
                --it;
                return every_element && !past_last && it.has_value();
            }());

            SUCCEED();
        }

        // ── Invalidation Tests ──────────────────────────────────────────────
        TEST_F(iterator_test, invalidation__insert) {
            // Inserting doesn't move existing elements, so an iterator keeps
            // pointing at the same element and sees its new neighbours.
            static_assert([] {
                collections::btree<int> tree{5};
                const auto five = tree.begin();
                const auto end = tree.end();
                const int* const address = &*five;
                for (int i = 0; i < 10; ++i) {
                    static_cast<void>(tree.emplace(i));
                }
                return &*five == address &&
                    *five == 5 &&
                    *std::prev(five) == 4 &&
                    *std::next(five) == 6 &&
                    five != tree.begin() &&
                    end == tree.end() &&
                    *std::prev(end) == 9;
            }());

            SUCCEED();
        }
    } // namespace iterator

    // ── const_iterator Tests ────────────────────────────────────────────────
    namespace const_iterator {
        // ── Trait Tests ─────────────────────────────────────────────────────
        TEST_F(const_iterator_test, traits) {
            // It's a bidirectional iterator, by its tags and by the C++20
            // concepts, but not a random-access one.
            static_assert(
                std::is_same_v<
                    int_const_iterator::iterator_category,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::is_same_v<
                    int_const_iterator::iterator_concept,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::is_same_v<
                    std::iterator_traits<
                        int_const_iterator
                    >::iterator_category,
                    std::bidirectional_iterator_tag
                >
            );

            static_assert(
                std::bidirectional_iterator<int_const_iterator>
            );

            static_assert(
                std::bidirectional_iterator<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                !std::random_access_iterator<int_const_iterator>
            );

            // Its member types match the tree's.
            static_assert(
                std::is_same_v<
                    int_const_iterator::value_type,
                    collections::btree<int>::value_type
                >
            );

            static_assert(
                std::is_same_v<
                    int_const_iterator::difference_type,
                    collections::btree<int>::difference_type
                >
            );

            static_assert(
                std::is_same_v<
                    int_const_iterator::size_type,
                    collections::btree<int>::size_type
                >
            );

            // Elements are read-only through it, as with `std::set`, so
            // something like `*tree.begin() = 100;` doesn't compile and
            // can't break the tree's ordering.
            static_assert(
                std::is_same_v<int_const_iterator::reference, const int&>
            );

            static_assert(
                std::is_same_v<int_const_iterator::pointer, const int*>
            );

            static_assert(
                std::is_same_v<
                    std::iter_reference_t<int_const_iterator>,
                    const int&
                >
            );

            static_assert(
                !std::is_assignable_v<
                    decltype(*std::declval<const int_const_iterator&>()),
                    int
                >
            );

            static_assert(
                !std::indirectly_writable<int_const_iterator, int>
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_const_iterator&>().value()
                    ),
                    std::optional<std::reference_wrapper<const int>>
                >
            );

            // That holds for class types too: only their `const` members
            // can be used.
            static_assert(
                std::is_same_v<
                    collections::btree<std::string>::const_iterator::reference,
                    const std::string&
                >
            );

            static_assert(
                !std::is_assignable_v<
                    std::iter_reference_t<
                        collections::btree<std::string>::const_iterator
                    >,
                    std::string
                >
            );

            // A tree is a bidirectional range of these iterators, so the
            // standard algorithms and views work on it.
            static_assert(
                std::is_same_v<
                    std::ranges::iterator_t<const int_tree>,
                    int_const_iterator
                >
            );

            static_assert(std::ranges::bidirectional_range<const int_tree>);

            static_assert(std::ranges::common_range<const int_tree>);

            static_assert([] {
                collections::btree<int> tree{5, 3, 8, 1, 4};
                const auto found = std::ranges::find(std::as_const(tree), 4);
                return found != tree.cend() &&
                    *found == 4 &&
                    std::ranges::distance(std::as_const(tree)) == 5 &&
                    std::ranges::equal(
                        std::as_const(tree) | std::views::reverse,
                        std::vector{8, 5, 4, 3, 1}
                    );
            }());

            SUCCEED();
        }

        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(const_iterator_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_nothrow_default_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                !std::is_trivially_default_constructible_v<
                    int_const_iterator
                >
            );

            // It doesn't point at an element...
            static_assert(!int_const_iterator().has_value());

            static_assert(
                !int_const_iterator().value().has_value()
            );

            // ...and two of them compare equal.
            static_assert(
                int_const_iterator() ==
                int_const_iterator()
            );

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__btree) {
            static_assert(
                std::is_nothrow_constructible_v<
                    int_const_iterator,
                    const int_tree&
                >
            );

            // Any tree can make one, `const` or not.
            static_assert(
                std::is_nothrow_constructible_v<int_const_iterator, int_tree&>
            );

            // It's `explicit`, so a tree doesn't silently become an
            // iterator.
            static_assert(
                !std::is_convertible_v<
                    const int_tree&,
                    int_const_iterator
                >
            );

            // It points at the smallest element, like `cbegin()`.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const int_const_iterator it(tree);
                return it == tree.cbegin() && *it == 3;
            }());

            // For an empty tree, it's the end.
            static_assert([] {
                collections::btree<int> tree;
                const int_const_iterator it(tree);
                return it == tree.cend() && !it.has_value();
            }());

            // The tree's comparator decides which element comes first.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                const auto it = decltype(tree)::const_iterator(tree);
                return *it == 8;
            }());

            // It can walk the whole tree, and step back from the end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                int_const_iterator it(tree);
                std::vector<int> seen;
                for (; it != tree.cend(); ++it) {
                    seen.push_back(*it);
                }
                --it;
                return seen == std::vector{3, 5, 8} && *it == 8;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__copy) {
            static_assert(
                std::is_copy_constructible_v<int_const_iterator>
            );

            static_assert(
                std::is_nothrow_copy_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            // A copy points at the same element...
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto original = std::next(tree.cbegin());
                const int_const_iterator copy(original);
                return copy == original && &*copy == &*original;
            }());

            // ...but moves independently of the original.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto original = tree.cbegin();
                int_const_iterator copy(original);
                ++copy;
                return *original == 3 && *copy == 5;
            }());

            // A copy of the end can still step back to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto end = tree.cend();
                int_const_iterator copy(end);
                --copy;
                return *copy == 8;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__move) {
            static_assert(
                std::is_move_constructible_v<int_const_iterator>
            );

            static_assert(
                std::is_nothrow_move_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_constructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            // The new iterator points where the old one did.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto original = std::next(tree.cbegin());
                const int* const address = &*original;
                const int_const_iterator moved(
                    std::move(original)
                );
                return &*moved == address;
            }());

            // A moved end can still step back to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto end = tree.cend();
                int_const_iterator moved(std::move(end));
                --moved;
                return *moved == 8;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, constructors__iterator) {
            // An `iterator` converts to a `const_iterator` implicitly...
            static_assert(
                std::is_nothrow_convertible_v<
                    int_iterator,
                    int_const_iterator
                >
            );

            // ...but not the other way round.
            static_assert(
                !std::is_constructible_v<
                    int_iterator,
                    int_const_iterator
                >
            );

            // The result points at the same element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto it = std::next(tree.begin());
                const int_const_iterator converted = it;
                return converted == it && &*converted == &*it;
            }());

            // A converted end can still step back to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                int_const_iterator end = tree.end();
                --end;
                return *end == 8;
            }());

            // A default-constructed `iterator` converts to a
            // default-constructed `const_iterator`.
            static_assert(
                int_const_iterator(
                    int_iterator()
                ) == int_const_iterator()
            );

            SUCCEED();
        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(const_iterator_test, destructor) {
            static_assert(
                std::is_destructible_v<int_const_iterator>
            );

            static_assert(
                std::is_destructible_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_destructible_v<
                    int_const_iterator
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
                std::is_copy_assignable_v<int_const_iterator>
            );

            static_assert(
                std::is_copy_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_copy_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_nothrow_copy_assignable_v<
                    int_const_iterator
                >
            );

            // Assignment returns a reference to the iterator assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_const_iterator&>() =
                        std::declval<const int_const_iterator&>()
                    ),
                    int_const_iterator&
                >
            );

            // The iterator then points where the other one does.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cbegin();
                const auto last = std::prev(tree.cend());
                it = last;
                return it == last && *it == 8;
            }());

            // It can be pointed into another tree, and steps back from that
            // tree's end.
            static_assert([] {
                collections::btree<int> first{1, 2};
                collections::btree<int> second{8, 9};
                auto it = first.cbegin();
                const auto end = second.cend();
                it = end;
                --it;
                return *it == 9;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__move_assign) {
            static_assert(
                std::is_move_assignable_v<int_const_iterator>
            );

            static_assert(
                std::is_move_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    int_const_iterator
                >
            );

            static_assert(
                std::is_trivially_move_assignable_v<
                    collections::btree<std::string>::const_iterator
                >
            );

            static_assert(
                std::is_nothrow_move_assignable_v<
                    int_const_iterator
                >
            );

            // Assignment returns a reference to the iterator assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_const_iterator&>() =
                        std::declval<int_const_iterator&&>()
                    ),
                    int_const_iterator&
                >
            );

            // The iterator then points where the other one did.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cbegin();
                auto last = std::prev(tree.cend());
                it = std::move(last);
                return *it == 8;
            }());

            // It can be pointed into another tree, and steps back from that
            // tree's end.
            static_assert([] {
                collections::btree<int> first{1, 2};
                collections::btree<int> second{8, 9};
                auto it = first.cbegin();
                it = second.cend();
                --it;
                return *it == 9;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__equality) {
            // `==` and `!=` give `bool` and never throw.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_const_iterator&>() ==
                        std::declval<const int_const_iterator&>()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_const_iterator&>() ==
                    std::declval<const int_const_iterator&>()
                )
            );

            static_assert(
                std::equality_comparable<int_const_iterator>
            );

            // Iterators at the same position are equal, however they got
            // there; at different positions, they aren't.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                return tree.cbegin() == tree.cbegin() &&
                    std::next(tree.cbegin(), 2) == std::prev(tree.cend()) &&
                    tree.cbegin() != std::next(tree.cbegin()) &&
                    !(tree.cbegin() == tree.cend()) &&
                    tree.cend() == tree.cend() &&
                    !(tree.cend() != tree.cend());
            }());

            // The start equals the end exactly when the tree is empty.
            static_assert([] {
                collections::btree<int> tree;
                const bool equal_when_empty = tree.cbegin() == tree.cend();
                static_cast<void>(tree.emplace(1));
                return equal_when_empty && tree.cbegin() != tree.cend();
            }());

            // Equal values in different trees are different positions.
            static_assert([] {
                collections::btree<int> first{1};
                collections::btree<int> second{1};
                return first.cbegin() != second.cbegin();
            }());

            // It compares with the other kind of iterator, either way
            // round.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                return tree.cbegin() == tree.begin() &&
                    tree.begin() == tree.cbegin() &&
                    tree.cbegin() != tree.end() &&
                    tree.end() != tree.cbegin();
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__dereference) {
            // It gives the iterator's `reference` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        *std::declval<const int_const_iterator&>()
                    ),
                    int_const_iterator::reference
                >
            );

            static_assert(
                noexcept(
                    *std::declval<const int_const_iterator&>()
                )
            );

            // It gives each element in place in the tree, not a copy.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto it = tree.cbegin();
                const auto last = std::prev(tree.cend());
                return *it == 3 &&
                    &*it == &*it &&
                    &*it == &tree.minimum()->get() &&
                    *std::next(it) == 5 &&
                    *last == 8 &&
                    &*last == &tree.maximum()->get();
            }());

            // Strings work too.
            const collections::btree<std::string> words{"pear", "apple"};

            EXPECT_EQ(*words.cbegin(), "apple");
            EXPECT_EQ(*std::next(words.cbegin()), "pear");
        }

        TEST_F(const_iterator_test, operators__arrow) {
            // It gives the iterator's `pointer` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_const_iterator&>()
                            .operator->()
                    ),
                    int_const_iterator::pointer
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_const_iterator&>()
                        .operator->()
                )
            );

            // It points at the element, so its members can be reached.
            static_assert([] {
                collections::btree<std::pair<int, int>> tree{
                    {2, 20},
                    {1, 10}
                };
                const auto it = tree.cbegin();
                return it->first == 1 &&
                    it->second == 10 &&
                    it.operator->() == &*it &&
                    std::next(it)->second == 20;
            }());

            // Strings work too.
            const collections::btree<std::string> words{"pear", "apple"};

            EXPECT_EQ(words.cbegin()->size(), 5);
        }

        TEST_F(const_iterator_test, operators__pre_increment) {
            // It returns the iterator itself and never throws.
            static_assert(
                std::is_same_v<
                    decltype(++std::declval<int_const_iterator&>()),
                    int_const_iterator&
                >
            );

            static_assert(
                noexcept(++std::declval<int_const_iterator&>())
            );

            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cbegin();
                auto& result = ++it;
                return &result == &it && *it == 5;
            }());

            // It visits every element in sorted order, whatever shape the
            // tree is, and then reaches the end.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = tree.cbegin();
                    for (int i = 0; i < 7; ++i) {
                        seen.push_back(*it);
                        ++it;
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7} ||
                        it != tree.cend() ||
                        it.has_value()) {
                        return false;
                    }
                }
                return true;
            }());

            // A larger tree, built in a scrambled order, is walked in full.
            static_assert([] {
                collections::btree<int> tree;
                for (int i = 0; i < 100; ++i) {
                    // 37 and 100 share no factors, so this visits every
                    // value from 0 to 99 once.
                    static_cast<void>(tree.emplace((i * 37) % 100));
                }
                int expected = 0;
                for (auto it = tree.cbegin(); it != tree.cend(); ++it) {
                    if (*it != expected) {
                        return false;
                    }
                    ++expected;
                }
                return expected == 100;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                auto it = tree.cbegin();
                const int first = *it;
                ++it;
                const int second = *it;
                ++it;
                return first == 8 && second == 5 && *it == 3;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__post_increment) {
            // It returns a copy of the old position and never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_const_iterator&>()++),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_const_iterator&>()++)
            );

            // The copy is where the iterator was; the iterator moves on.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cbegin();
                const auto old = it++;
                return old == tree.cbegin() && *old == 3 && *it == 5;
            }());

            // From the last element, it moves to the end.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = std::prev(tree.cend());
                const auto old = it++;
                return *old == 8 && it == tree.cend();
            }());

            // It visits every element in sorted order, whatever shape the
            // tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    for (auto it = tree.cbegin(); it != tree.cend();) {
                        seen.push_back(*it++);
                    }
                    if (seen != std::vector{1, 2, 3, 4, 5, 6, 7}) {
                        return false;
                    }
                }
                return true;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__pre_decrement) {
            // It returns the iterator itself and never throws.
            static_assert(
                std::is_same_v<
                    decltype(--std::declval<int_const_iterator&>()),
                    int_const_iterator&
                >
            );

            static_assert(
                noexcept(--std::declval<int_const_iterator&>())
            );

            // Stepping back from the end gives the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cend();
                auto& result = --it;
                return &result == &it && *it == 8;
            }());

            // It visits every element in reverse order, whatever shape the
            // tree is, and stops at the start.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = tree.cend();
                    for (int i = 0; i < 7; ++i) {
                        --it;
                        seen.push_back(*it);
                    }
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1} ||
                        it != tree.cbegin()) {
                        return false;
                    }
                }
                return true;
            }());

            // Stepping forward and back returns to the same element, at
            // every position in every shape.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    for (auto it = tree.cbegin(); it != tree.cend(); ++it) {
                        auto copy = it;
                        ++copy;
                        --copy;
                        if (copy != it) {
                            return false;
                        }
                    }
                }
                return true;
            }());

            // The tree's comparator decides the order.
            static_assert([] {
                collections::btree<int, std::greater<int>> tree(
                    {5, 3, 8},
                    std::greater<int>()
                );
                auto it = tree.cend();
                --it;
                return *it == 3;
            }());

            // The end steps back to the tree's current last element, even
            // one added after the iterator was made.
            static_assert([] {
                collections::btree<int> tree{5};
                auto end = tree.cend();
                static_cast<void>(tree.emplace(9));
                --end;
                return *end == 9;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, operators__post_decrement) {
            // It returns a copy of the old position and never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<int_const_iterator&>()--),
                    int_const_iterator
                >
            );

            static_assert(
                noexcept(std::declval<int_const_iterator&>()--)
            );

            // The copy is where the iterator was; the iterator moves back.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = std::next(tree.cbegin());
                const auto old = it--;
                return *old == 5 && *it == 3;
            }());

            // From the end, it moves to the last element.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                auto it = tree.cend();
                const auto old = it--;
                return old == tree.cend() && *it == 8;
            }());

            // It visits every element in reverse order, whatever shape the
            // tree is.
            static_assert([] {
                for (const auto& order : shapes) {
                    collections::btree<int> tree(
                        std::begin(order),
                        std::end(order)
                    );
                    std::vector<int> seen;
                    auto it = std::prev(tree.cend());
                    for (int i = 0; i < 6; ++i) {
                        seen.push_back(*it--);
                    }
                    seen.push_back(*it);
                    if (seen != std::vector{7, 6, 5, 4, 3, 2, 1} ||
                        it != tree.cbegin()) {
                        return false;
                    }
                }
                return true;
            }());

            SUCCEED();
        }

        // ── Method Tests ────────────────────────────────────────────────────
        TEST_F(const_iterator_test, methods__value) {
            // It returns an optional reference to the element and never
            // throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_const_iterator&>()
                            .value()
                    ),
                    std::optional<
                        std::reference_wrapper<
                            std::remove_reference_t<
                                int_const_iterator::reference
                            >
                        >
                    >
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_const_iterator&>()
                        .value()
                )
            );

            // A default-constructed iterator and the end have no value.
            static_assert(
                !int_const_iterator().value().has_value()
            );

            static_assert([] {
                collections::btree<int> tree{5};
                return !tree.cend().value().has_value();
            }());

            // Otherwise it refers to the element itself, not a copy.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                const auto it = std::next(tree.cbegin());
                const auto value = it.value();
                return value.has_value() &&
                    value->get() == 5 &&
                    &value->get() == &*it;
            }());

            SUCCEED();
        }

        TEST_F(const_iterator_test, methods__has_value) {
            // It returns `bool` and never throws.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_const_iterator&>()
                            .has_value()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_const_iterator&>()
                        .has_value()
                )
            );

            // A default-constructed iterator, the end, and the start of an
            // empty tree have no value.
            static_assert(!int_const_iterator().has_value());

            static_assert([] {
                collections::btree<int> tree;
                return !tree.cbegin().has_value() && !tree.cend().has_value();
            }());

            // Every element has one; stepping past the last loses it and
            // stepping back regains it.
            static_assert([] {
                collections::btree<int> tree{5, 3, 8};
                bool every_element = true;
                for (auto it = tree.cbegin(); it != tree.cend(); ++it) {
                    every_element = every_element && it.has_value();
                }
                auto it = std::prev(tree.cend());
                ++it;
                const bool past_last = it.has_value();
                --it;
                return every_element && !past_last && it.has_value();
            }());

            SUCCEED();
        }

        // ── Invalidation Tests ──────────────────────────────────────────────
        TEST_F(const_iterator_test, invalidation__insert) {
            // Inserting doesn't move existing elements, so an iterator keeps
            // pointing at the same element and sees its new neighbours.
            static_assert([] {
                collections::btree<int> tree{5};
                const auto five = tree.cbegin();
                const auto end = tree.cend();
                const int* const address = &*five;
                for (int i = 0; i < 10; ++i) {
                    static_cast<void>(tree.emplace(i));
                }
                return &*five == address &&
                    *five == 5 &&
                    *std::prev(five) == 4 &&
                    *std::next(five) == 6 &&
                    five != tree.cbegin() &&
                    end == tree.cend() &&
                    *std::prev(end) == 9;
            }());

            SUCCEED();
        }
    } // namespace const_iterator

    // ── node_type Tests ─────────────────────────────────────────────────────
    namespace node_type {
        // ── Trait Tests ─────────────────────────────────────────────────────
        TEST_F(node_type_test, traits) {
            // It holds the tree's elements, and gives write access to them:
            // once a node is out of the tree, changing its value can't break
            // the tree's ordering.
            static_assert(
                std::is_same_v<int_node_type::value_type, int>
            );

            static_assert(
                std::is_same_v<
                    collections::btree<std::string>::node_type::value_type,
                    std::string
                >
            );

            static_assert(
                std::is_same_v<int_node_type::reference, int&>
            );

            // Each kind of tree has its own node type.
            static_assert(
                !std::is_same_v<
                    int_node_type,
                    collections::btree<int, std::greater<int>>::node_type
                >
            );

            static_assert(
                !std::is_same_v<
                    int_node_type,
                    collections::btree<long>::node_type
                >
            );

            // It owns its node, so it can be moved but not copied, like
            // `std::unique_ptr`.
            static_assert(std::is_nothrow_move_constructible_v<int_node_type>);

            static_assert(std::is_nothrow_move_assignable_v<int_node_type>);

            static_assert(!std::is_copy_constructible_v<int_node_type>);

            static_assert(!std::is_copy_assignable_v<int_node_type>);

            static_assert(!std::is_trivially_copyable_v<int_node_type>);

            static_assert(std::movable<int_node_type>);

            SUCCEED();
        }

        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(node_type_test, constructors__default) {
            static_assert(std::is_default_constructible_v<int_node_type>);

            static_assert(
                std::is_default_constructible_v<
                    collections::btree<std::string>::node_type
                >
            );

            static_assert(
                std::is_nothrow_default_constructible_v<int_node_type>
            );

            static_assert(
                !std::is_trivially_default_constructible_v<int_node_type>
            );

            // A default-constructed handle is empty in every way it can be
            // asked.
            static_assert(int_node_type().empty());

            static_assert(!int_node_type());

            static_assert(!int_node_type().value().has_value());

            // Two empty handles compare equal.
            static_assert(int_node_type() == int_node_type());

            static_assert(!(int_node_type() != int_node_type()));

            // A tree whose allocator has no default constructor can still
            // make an empty handle, since it doesn't hold an allocator yet.
            static_assert(
                std::is_nothrow_default_constructible_v<
                    collections::btree<
                        int,
                        std::less<int>,
                        counting_allocator<int>
                    >::node_type
                >
            );

            SUCCEED();
        }

        TEST_F(node_type_test, constructors__copy) {
            // Copying would leave two handles owning one node.
            static_assert(!std::is_copy_constructible_v<int_node_type>);

            static_assert(
                !std::is_copy_constructible_v<
                    collections::btree<std::string>::node_type
                >
            );

            static_assert(
                !std::is_constructible_v<int_node_type, int_node_type&>
            );

            SUCCEED();
        }

        TEST_F(node_type_test, constructors__move) {
            static_assert(std::is_move_constructible_v<int_node_type>);

            static_assert(
                std::is_move_constructible_v<
                    collections::btree<std::string>::node_type
                >
            );

            static_assert(
                std::is_nothrow_move_constructible_v<int_node_type>
            );

            static_assert(
                !std::is_trivially_move_constructible_v<int_node_type>
            );

            // Moving an empty handle gives an empty handle, and leaves the
            // original empty.
            static_assert([] {
                int_node_type original;
                const int_node_type moved(std::move(original));
                return moved.empty() &&
                    !moved &&
                    !moved.value().has_value() &&
                    original.empty();
            }());

            SUCCEED();
        }

        // ── Destructor Tests ────────────────────────────────────────────────
        TEST_F(node_type_test, destructor) {
            static_assert(std::is_destructible_v<int_node_type>);

            static_assert(std::is_nothrow_destructible_v<int_node_type>);

            // It gives back its node, so it isn't trivial.
            static_assert(!std::is_trivially_destructible_v<int_node_type>);

            static_assert(
                !std::is_trivially_destructible_v<
                    collections::btree<std::string>::node_type
                >
            );

            // Destroying an empty handle does nothing, including at compile
            // time.
            static_assert([] {
                {
                    const int_node_type handle;
                }
                return true;
            }());

            SUCCEED();
        }

        // ── Operator Tests ──────────────────────────────────────────────────
        TEST_F(node_type_test, operators__copy_assign) {
            static_assert(!std::is_copy_assignable_v<int_node_type>);

            static_assert(
                !std::is_copy_assignable_v<
                    collections::btree<std::string>::node_type
                >
            );

            static_assert(
                !std::is_assignable_v<int_node_type&, int_node_type&>
            );

            SUCCEED();
        }

        TEST_F(node_type_test, operators__move_assign) {
            static_assert(std::is_move_assignable_v<int_node_type>);

            static_assert(std::is_nothrow_move_assignable_v<int_node_type>);

            static_assert(!std::is_trivially_move_assignable_v<int_node_type>);

            // Assignment returns a reference to the handle assigned to.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_node_type&>() =
                        std::declval<int_node_type&&>()
                    ),
                    int_node_type&
                >
            );

            static_assert([] {
                int_node_type handle;
                int_node_type other;
                return &(handle = std::move(other)) == &handle;
            }());

            // Assigning an empty handle leaves both empty.
            static_assert([] {
                int_node_type handle;
                int_node_type other;
                handle = std::move(other);
                return handle.empty() && other.empty();
            }());

            // Moving a handle into itself leaves it as it was.
            static_assert([] {
                int_node_type handle;
                int_node_type& self = handle;
                handle = std::move(self);
                return handle.empty();
            }());

            SUCCEED();
        }

        TEST_F(node_type_test, operators__equality) {
            // `==` and `!=` give `bool` and never throw.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_node_type&>() ==
                        std::declval<const int_node_type&>()
                    ),
                    bool
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<const int_node_type&>() !=
                        std::declval<const int_node_type&>()
                    ),
                    bool
                >
            );

            static_assert(
                noexcept(
                    std::declval<const int_node_type&>() ==
                    std::declval<const int_node_type&>()
                )
            );

            static_assert(
                noexcept(
                    std::declval<const int_node_type&>() !=
                    std::declval<const int_node_type&>()
                )
            );

            // Empty handles are equal to each other, and to themselves.
            static_assert([] {
                const int_node_type first;
                const int_node_type second;
                return first == second &&
                    !(first != second) &&
                    first == first &&
                    !(first != first);
            }());

            SUCCEED();
        }

        TEST_F(node_type_test, operators__bool) {
            // It's `explicit`, so a handle can be tested in an `if` but
            // doesn't silently turn into a number or a `bool` argument.
            static_assert(std::is_constructible_v<bool, int_node_type>);

            static_assert(!std::is_convertible_v<int_node_type, bool>);

            static_assert(
                noexcept(
                    static_cast<bool>(std::declval<const int_node_type&>())
                )
            );

            // An empty handle is false, and agrees with `empty()`.
            static_assert([] {
                const int_node_type handle;
                bool tested = true;
                if (handle) {
                    tested = false;
                }
                return tested &&
                    !static_cast<bool>(handle) &&
                    static_cast<bool>(handle) == !handle.empty();
            }());

            SUCCEED();
        }

        TEST_F(node_type_test, operators__dereference) {
            // It gives write access to the value, and never throws. (Only a
            // handle holding a node may be dereferenced.)
            static_assert(
                std::is_same_v<
                    decltype(*std::declval<const int_node_type&>()),
                    int_node_type::reference
                >
            );

            static_assert(
                std::is_same_v<
                    decltype(
                        *std::declval<
                            const collections::btree<std::string>::node_type&
                        >()
                    ),
                    std::string&
                >
            );

            static_assert(noexcept(*std::declval<const int_node_type&>()));

            SUCCEED();
        }

        // ── Method Tests ────────────────────────────────────────────────────
        TEST_F(node_type_test, methods__empty) {
            // It returns `bool`, never throws, and works on a const handle.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_node_type&>().empty()),
                    bool
                >
            );

            static_assert(
                noexcept(std::declval<const int_node_type&>().empty())
            );

            // A default-constructed or moved-from handle is empty.
            static_assert(int_node_type().empty());

            static_assert([] {
                int_node_type original;
                const int_node_type moved(std::move(original));
                return original.empty() && moved.empty();
            }());

            SUCCEED();
        }

        TEST_F(node_type_test, methods__value) {
            // It returns an optional, writable reference to the value and
            // never throws.
            static_assert(
                std::is_same_v<
                    decltype(std::declval<const int_node_type&>().value()),
                    std::optional<std::reference_wrapper<int>>
                >
            );

            static_assert(
                noexcept(std::declval<const int_node_type&>().value())
            );

            // An empty handle has no value.
            static_assert(!int_node_type().value().has_value());

            static_assert([] {
                int_node_type original;
                const int_node_type moved(std::move(original));
                return !original.value().has_value() &&
                    !moved.value().has_value();
            }());

            SUCCEED();
        }

        TEST_F(node_type_test, methods__swap) {
            // It returns nothing and works through `std::swap` too.
            static_assert(
                std::is_same_v<
                    decltype(
                        std::declval<int_node_type&>().swap(
                            std::declval<int_node_type&>()
                        )
                    ),
                    void
                >
            );

            static_assert(std::is_swappable_v<int_node_type>);

            // It can't throw when the allocators are always equal or follow
            // the nodes when swapped...
            static_assert(
                noexcept(
                    std::declval<int_node_type&>().swap(
                        std::declval<int_node_type&>()
                    )
                )
            );

            static_assert(
                std::is_nothrow_swappable_v<
                    collections::btree<
                        int,
                        std::less<int>,
                        propagating_allocator<int>
                    >::node_type
                >
            );

            static_assert(
                noexcept(
                    std::declval<
                        collections::btree<
                            int,
                            std::less<int>,
                            propagating_allocator<int>
                        >::node_type&
                    >().swap(
                        std::declval<
                            collections::btree<
                                int,
                                std::less<int>,
                                propagating_allocator<int>
                            >::node_type&
                        >()
                    )
                )
            );

            // ...but isn't promised when they may differ and stay put.
            static_assert(
                !noexcept(
                    std::declval<
                        collections::btree<
                            int,
                            std::less<int>,
                            id_allocator<int>
                        >::node_type&
                    >().swap(
                        std::declval<
                            collections::btree<
                                int,
                                std::less<int>,
                                id_allocator<int>
                            >::node_type&
                        >()
                    )
                )
            );

            // Swapping empty handles leaves both empty, whichever way it's
            // done.
            static_assert([] {
                int_node_type first;
                int_node_type second;
                first.swap(second);
                const bool after_member = first.empty() && second.empty();
                std::swap(first, second);
                first.swap(first);
                return after_member && first.empty() && second.empty();
            }());

            SUCCEED();
        }
    } // namespace node_type
} // namespace collections::btree_testing