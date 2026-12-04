// ISO C Includes

// ISO C++ Includes
#include <functional>
#include <iterator>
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
    // ── Test Fixtures ───────────────────────────────────────────────────────
    namespace {
        class btree_test : public ::testing::Test {};

        class iterator_test : public ::testing::Test {};

        class const_iterator_test : public ::testing::Test {};

        // ── Test Helpers ────────────────────────────────────────────────────
        // A comparator with state, so a test can tell which instance a
        // btree is holding.
        struct id_compare {
            int id = 0;

            [[nodiscard]]
            constexpr auto operator()(
                const int lhs,
                const int rhs
            ) const noexcept -> bool {
                return lhs < rhs;
            }
        };

        // An allocator with state. Unlike `std::allocator`, two of these
        // only compare equal when their ids match, so a test can tell which
        // instance a btree is holding.
        template<typename T>
        struct id_allocator {
            using value_type = T;

            int id = 0;

            constexpr id_allocator() noexcept = default;

            explicit constexpr id_allocator(const int id) noexcept : id(id) {}

            // Needed so the btree can rebind this to its node type and back.
            template<typename U>
            constexpr id_allocator(
                const id_allocator<U>& other
            ) noexcept : id(other.id) {}

            [[nodiscard]]
            constexpr auto allocate(const std::size_t n) -> T* {
                return std::allocator<T>().allocate(n);
            }

            constexpr void deallocate(
                T* const p,
                const std::size_t n
            ) noexcept {
                std::allocator<T>().deallocate(p, n);
            }

            [[nodiscard]]
            constexpr auto operator==(
                const id_allocator&
            ) const noexcept -> bool = default;
        };

        // Collects a btree's elements in iteration order.
        // TODO: Switch to `begin()`/`end()` once they are implemented.
        template<typename Tree>
        [[nodiscard]]
        constexpr auto to_vector(
            const Tree& tree
        ) -> std::vector<typename Tree::value_type> {
            std::vector<typename Tree::value_type> result;
            for (
                    typename Tree::const_iterator it(tree);
                    it.has_value();
                    ++it
                ) {
                result.push_back(*it);
            }
            return result;
        }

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
