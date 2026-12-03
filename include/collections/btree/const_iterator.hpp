#ifndef COLLECTIONS_BTREE_CONST_ITERATOR_HPP
#define COLLECTIONS_BTREE_CONST_ITERATOR_HPP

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
    class const_iterator {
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
        // ── Friends ─────────────────────────────────────────────────────
        friend class btree;

        // ── Fields ──────────────────────────────────────────────────────
        struct node<value_type>* node;

    public:
        // ── Constructors ────────────────────────────────────────────────
        // TODO: Need to test
        constexpr const_iterator() noexcept : node(nullptr) {}

        // TODO: Need to test
        explicit constexpr const_iterator(
            const btree<value_type, compare, allocator_type>& tree
        ) : node(tree.min) {}

        constexpr const_iterator(const const_iterator&) = default;

        constexpr const_iterator(const_iterator&&) noexcept = default;

        // ── Destructor ──────────────────────────────────────────────────
        constexpr ~const_iterator() noexcept = default;

        // ── Overloaded Operators ────────────────────────────────────────
        constexpr auto operator=(
            const const_iterator&
        ) -> const_iterator& = default;

        constexpr auto operator=(
            const_iterator&&
        ) noexcept -> const_iterator& = default;

        constexpr auto operator==(
            const const_iterator&
        ) const noexcept -> bool = default;

        constexpr auto operator!=(
            const const_iterator&
        ) const noexcept -> bool = default;

        // TODO: Need to test
        constexpr auto operator*() const noexcept -> reference {
            return this->node->value;
        }

        // TODO: Need to test
        constexpr auto operator->() const noexcept -> pointer {
            return std::addressof(this->node->value);
        }

        // TODO: Need to implement
        constexpr auto operator++() noexcept -> const_iterator&;

        // TODO: Need to test
        constexpr auto operator++(int) noexcept -> const_iterator& {
            const_iterator tmp = this;
            ++*this;
            return tmp;
        }

        // TODO: Need to implement
        constexpr auto operator--() noexcept -> const_iterator&;

        // TODO: Need to test
        constexpr auto operator--(int) noexcept -> const_iterator& {
            const_iterator tmp = *this;
            --*this;
            return tmp;
        }

        // ── Methods ─────────────────────────────────────────────────────
        [[nodiscard]]
        constexpr auto value() const noexcept -> std::optional<
            std::reference_wrapper<const value_type>
        > {
            this->node != nullptr
                ? std::optional<const_reference>(*this->node)
                : std::nullopt;
        }

        [[nodiscard]]
        constexpr auto has_value() const noexcept -> bool {
            return this->node != nullptr;
        }
    };
} // namespace collections::btree_types

#endif // #ifndef COLLECTIONS_BTREE_ITERATOR_HPP
