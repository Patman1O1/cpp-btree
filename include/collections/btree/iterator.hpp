#ifndef COLLECTIONS_BTREE_ITERATOR_HPP
#define COLLECTIONS_BTREE_ITERATOR_HPP

// ISO C Includes
#include <cstddef>

// ISO C++ Includes
#include <functional>
#include <iterator>
#include <memory>
#include <optional>

// Local Includes
#include <collections/btree/node.hpp>

namespace collections::btree_types {
    template<
        typename T,
        typename Compare = std::less<T>,
        typename Allocator = std::allocator<T>
    >
    class iterator {
    public:
        // ── Aliases ─────────────────────────────────────────────────────────
        using iterator_category = std::bidirectional_iterator_tag;

        using iterator_concept = std::bidirectional_iterator_tag;

        using value_type = T;

        using allocator_type = Allocator;

        using size_type = std::size_t;

        using difference_type = std::ptrdiff_t;

        using compare = Compare;
            
        using reference = value_type&;

        using const_reference = const value_type&;

        using pointer = std::allocator_traits<allocator_type>::pointer;

        using const_pointer = std::allocator_traits<
            allocator_type
        >::const_pointer;

    private:
        // ── Friends ─────────────────────────────────────────────────────────
        template<typename, typename, typename>
        friend class btree;

        // ── Fields ──────────────────────────────────────────────────────────
        struct node<value_type>* node;

    public:
        // ── Constructors ────────────────────────────────────────────────────
        // TODO: Need to test
        constexpr iterator() noexcept : node(nullptr) {}

        // TODO: Need to test
        explicit constexpr iterator(
            const btree<value_type, compare, allocator_type>& tree
        ) : node(tree.min) {}

        // TODO: Need to test
        constexpr iterator(const iterator&) = default;

        // TODO: Need to test
        constexpr iterator(iterator&& other) noexcept : node(other.node) {
            other.node = nullptr;
        }

        // ── Destructor ──────────────────────────────────────────────────────
        constexpr ~iterator() noexcept = default;

        // ── Operators ───────────────────────────────────────────────────────
        constexpr auto operator=(const iterator&) -> iterator& = default;

        constexpr auto operator=(
            iterator&&
        ) noexcept -> iterator& = default;

        constexpr auto operator=(
            std::initializer_list<value_type> values
        ) -> iterator&;

        [[nodiscard]]
        constexpr auto operator==(const iterator& other) const -> bool {
            return this->node == other.node;
        }

        // TODO: Need to test
        [[nodiscard]]
        constexpr auto operator*() const noexcept -> reference {
            return this->node->value;
        }

        // TODO: Need to test
        [[nodiscard]]
        constexpr auto operator->() const noexcept -> pointer {
            return std::addressof(this->node->value);
        }

        // TODO: Need to test
        constexpr auto operator++() noexcept -> iterator& {
            this->node = this->node->inorder_successor();
            return *this;
        }

        // TODO: Need to test
        constexpr auto operator++(int) noexcept -> iterator& {
            iterator tmp = *this;
            ++*this;
            return *this;
        }

        // TODO: Need to implement
        constexpr auto operator--() noexcept -> iterator&;

        // TODO: Need to test
        constexpr auto operator--(int) noexcept -> iterator& {
            iterator tmp = *this;
            --*this;
            return tmp;
        }
            
        // ── Methods ─────────────────────────────────────────────────────────
        [[nodiscard]]
        constexpr auto value() const noexcept -> std::optional<
            std::reference_wrapper<value_type>
        > {
            return this->node != nullptr 
                ? std::optional<reference>(this->node->value)
                : std::nullopt;
        }

        [[nodiscard]]
        constexpr auto has_value() const noexcept -> bool {
            return this->node != nullptr;
        }
    };
} // namespace collections::btree_types

#endif // #ifndef COLLECTIONS_BTREE_ITERATOR_HPP
