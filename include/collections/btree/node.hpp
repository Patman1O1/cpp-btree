#ifndef COLLECTIONS_BTREE_NODE_HPP
#define COLLECTIONS_BTREE_NODE_HPP

// ISO C++ Includes
#include <type_traits>
#include <utility>

namespace collections {
    // ── Forward Declarations ────────────────────────────────────────────────
    template<typename, typename, typename>
    class btree;

    namespace btree_types {
        // ── Forward Declarations ────────────────────────────────────────────
        template<typename, typename, typename>
        class iterator;

        template<typename, typename, typename>
        class const_iterator;

        template<typename>
        class node_type;

        // ── `struct node` Definition ────────────────────────────────────────
        template<typename T>
        struct node {
        public:
            // ── Type Aliases ────────────────────────────────────────────────
            using value_type = T;

        private:
            // ── Friends ─────────────────────────────────────────────────────
            template<typename, typename, typename>
            friend class btree;

            template<typename, typename, typename>
            friend class iterator;
            
            template<typename, typename, typename>
            friend class const_iterator;

            template<typename>
            friend class node_type;

            // ── Fields ──────────────────────────────────────────────────────
            value_type value;

            struct node* parent;

            struct node* left;

            struct node* right;

            // ── Constructors ────────────────────────────────────────────────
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


            // ── Destructor ──────────────────────────────────────────────────
            constexpr ~node() noexcept(
                std::is_nothrow_destructible_v<value_type>
            ) = default;

        
            // ── Operators ───────────────────────────────────────────────────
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

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto is_root() const noexcept -> bool {
                return this->parent == nullptr;
            }
 
            [[nodiscard]]
            constexpr auto has_left() const noexcept -> bool {
                return this->left != nullptr;
            }
 
            [[nodiscard]]
            constexpr auto has_right() const noexcept -> bool {
                return this->right != nullptr;
            }
 
            [[nodiscard]]
            constexpr auto is_leaf() const noexcept -> bool {
                return !this->has_left() && !this->has_right();
            }
 
            [[nodiscard]]
            constexpr auto inorder_successor() const noexcept -> struct node* {
                // Case 1: The node has a right subtree.
                // Find the leftmost node in the right subtree and return it.
                if (this->has_right()) {
                    struct node* node = this->right;
                    while (node->has_left()) {
                        node = node->left;
                    }
                    return node;
                }
 
                // Case 2: The node does not have a right subtree.
                // Climb up the tree until either a left node or the root node
                // is encountered (whichever comes first).
                const struct node* node = this;
                struct node* parent = this->parent;
                while (parent != nullptr && node == parent->right) {
                    node = parent;
                    parent = parent->parent;
                }
 
                return parent;
            }
 
            [[nodiscard]]
            constexpr auto inorder_predecessor()
                const noexcept -> struct node* {
                // Case 1: The node has a left subtree.
                // Find the rightmost node in the left subtree and return it.
                if (this->has_left()) {
                    struct node* node = this->left;
                    while (node->has_right()) {
                        node = node->right;
                    }
                    return node;
                }
 
                // Case 2: The node does not have a left subtree.
                // Climb up the tree until either a right node or the root node
                // is encountered (whichever comes first).
                const struct node* node = this;
                struct node* parent = this->parent;
                while (parent != nullptr && node == parent->left) {
                    node = parent;
                    parent = parent->parent;
                }
 
                return parent;
            }
        };
    } // namespace btree_types
} // namespace collections

#endif // #ifndef COLLECTIONS_BTREE_NODE_HPP
