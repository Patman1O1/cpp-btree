// ISO C Includes

// ISO C++ Includes
#include <string>
#include <type_traits>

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
    } // namespace

    // ── btree Tests ─────────────────────────────────────────────────────────
    namespace btree {
        // ── Constructor Tests ───────────────────────────────────────────────
        TEST_F(btree_test, constructors__default) {
            static_assert(
                std::is_default_constructible_v<collections::btree<int>>
            );

            static_assert(
                std::is_default_constructible_v<collections::btree<std::string>>
            );

            static_assert(
                !std::is_trivially_default_constructible_v<collections::btree<int>>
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
                collections::btree<int>().get_allocator() == std::allocator<int>()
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

        TEST_F(btree_test, constructors__alloc_and_compare) {
            constexpr auto alloc = std::allocator<int>();
            constexpr auto tree = collections::btree<int>(std::less<int>(), alloc);

            static_assert(alloc == tree.get_allocator());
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
