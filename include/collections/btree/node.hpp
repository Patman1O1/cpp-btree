#ifndef COLLECTIONS_BTREE_NODE_HPP
#define COLLECTIONS_BTREE_NODE_HPP

// ISO C Includes

// ISO C++ Includes
#include <type_traits>
#include <utility>

namespace collections {
    // ── `class btree` Forward Declaration ───────────────────────────────────
    template<typename T, typename Compare, typename Allocator>
    class btree;

    // ── `struct node` Definition ────────────────────────────────────────────
    template<typename T>
    struct node {
    public:
        // ── Type Aliases ────────────────────────────────────────────────────
        using value_type = T;

    private:
        // ── Friends ─────────────────────────────────────────────────────────
        template<typename, typename, typename>
        friend class btree;

        // ── Fields ──────────────────────────────────────────────────────────
        value_type value;

        struct node* parent;

        struct node* left;

        struct node* right;

        // ── Constructors ────────────────────────────────────────────────────
        constexpr node() noexcept(
            std::is_nothrow_default_constructible_v<value_type>
        ) : value(), parent(nullptr), left(nullptr), right(nullptr) {}

        template<typename... Args>
        explicit constexpr node(
            std::in_place_t,
            Args&&... args
        ) : value(std::forward<Args>(args)...),
            parent(nullptr),
            left(nullptr),
            right(nullptr) {}

        constexpr node(const struct node&) noexcept(
            std::is_nothrow_copy_constructible_v<value_type>
        ) = default;

        constexpr node(struct node&&) noexcept(
            std::is_nothrow_move_constructible_v<value_type>
        ) = default;


        // ── Destructor ──────────────────────────────────────────────────────
        constexpr ~node() noexcept(
            std::is_nothrow_destructible_v<value_type>
        ) = default;

        
        // ── Operators ───────────────────────────────────────────────────────
        constexpr auto operator=(const struct node&) noexcept(
            std::is_nothrow_copy_assignable_v<value_type>
        ) -> struct node& = default;

        constexpr auto operator=(struct node&&) noexcept(
            std::is_nothrow_move_assignable_v<value_type>
        ) -> struct node& = default;

        [[nodiscard]]
        constexpr auto operator==(const struct node& other) const -> bool {
            return this->value == other.value &&
                   this->parent == other.parent &&
                   this->left == other.left &&
                   this->right == other.right;
        }

        [[nodiscard]]
        constexpr auto operator!=(const struct node& other) const -> bool {
            return !(*this == other);
        }


        // ── Methods ─────────────────────────────────────────────────────────
    };
} // namespace collections

#endif // #ifndef COLLECTIONS_BTREE_NODE_HPP
