// ISO C Includes
#include <cstddef>

// ISO C++ Includes
#include <array>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <sstream>
#include <stdexcept>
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