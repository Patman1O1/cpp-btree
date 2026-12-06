#ifndef COLLECTIONS_BTREE_HPP
#define COLLECTIONS_BTREE_HPP

// ISO C Includes
#include <cstddef>

// ISO C++ Includes
#include <algorithm>
#include <concepts>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>

namespace collections {
    template<
        typename T,
        typename Compare = std::less<T>,
        typename Allocator = std::allocator<T>
    >
    class btree {
    public:
        // ── Forward Declarations (Public) ───────────────────────────────────
        class iterator;

        class const_iterator;

        class node_type;

        template<typename Iterator, typename NodeType>
        struct insert_return_type;

    private:
        // ── Forward Declarations (Private) ──────────────────────────────────
        struct node;

    public:
        // ── Aliases (Public) ────────────────────────────────────────────────
        using value_type = T;

        using allocator_type = Allocator;

        using compare_type = Compare;

        using size_type = std::size_t;

        using difference_type = std::ptrdiff_t;

        using ator_traits = std::allocator_traits<allocator_type>;

        using pointer = ator_traits::pointer;

        using const_pointer = ator_traits::const_pointer;

        using reference = value_type&;

        using const_reference = const value_type&;

        using reverse_iterator = std::reverse_iterator<iterator>;

        using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    private:
        // ── Aliases (Private) ───────────────────────────────────────────────
        using node_allocator_type = ator_traits::template rebind_alloc<
            struct node
        >;

        using node_ator_traits = std::allocator_traits<node_allocator_type>;

        // ── `struct node` ───────────────────────────────────────────────────
        struct node {
            // ── Fields ──────────────────────────────────────────────────────
            value_type value;

            struct node* parent;

            struct node* left;

            struct node* right;

            // ── Constructors ────────────────────────────────────────────────
            constexpr node() noexcept(
                std::is_nothrow_default_constructible_v<value_type>
            ) : value(),
                parent(nullptr),
                left(nullptr),
                right(nullptr) {}

            template<typename... Args>
            explicit constexpr node(
                const std::in_place_t,
                Args&&... args
            ) : value(std::forward<Args>(args)...),
                parent(nullptr),
                left(nullptr),
                right(nullptr) {}

            // ── Overloaded Operators ────────────────────────────────────────
            constexpr auto operator=(
                const struct node&
            ) noexcept(
                std::is_nothrow_copy_assignable_v<value_type>
            ) -> struct node& = default;

            constexpr auto operator=(
                struct node&&
            ) noexcept -> struct node& = default;

            [[nodiscard]]
            constexpr auto operator==(
                const struct node& other
            ) const noexcept -> bool {
                return this->value == other.value &&
                this->parent == other.parent &&
                this->left == other.left &&
                this->right == other.right;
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

        // ── Fields ──────────────────────────────────────────────────────────
        struct node* root;

        struct node* min;

        struct node* max;

        std::size_t sz;

        [[no_unique_address]]
        node_allocator_type alloc;

        [[no_unique_address]]
        compare_type cmp;

        // ── Methods (Private) ───────────────────────────────────────────────
        template<typename... Args>
        [[nodiscard]]
        constexpr auto construct_node(
            Args&&... args
        ) -> struct node* {
            struct node* node = node_ator_traits::allocate(this->alloc, 1);
            try {
                node_ator_traits::construct(
                    this->alloc,
                    node,
                    std::forward<Args>(args)...
                );
            } catch (...) {
                // Deallocate the memory on the heap that was reserved for
                // the node.
                node_ator_traits::deallocate(this->alloc, node, 1);
                throw;
            }
            return node;
        }

        constexpr void destroy_node(struct node* node) noexcept {
            node_ator_traits::destroy(this->alloc, node);
            node_ator_traits::deallocate(this->alloc, node, 1);
        }

        [[nodiscard]]
        constexpr auto insert_node(
            struct node* const node
        ) noexcept(
            std::is_nothrow_invocable_v<
                compare_type&,
                const_reference,
                const_reference
            >
        ) -> std::pair<struct node*, bool> {
            // Ensure `node` is detached.
            node->parent = node->left = node->right = nullptr;

            // Track whether we only ever went left/right; if so, `node`
            // becomes the new minimum/maximum.
            bool is_new_min = true;
            bool is_new_max = true;

            struct node** pos = &this->root;
            while (*pos != nullptr) {
                // Attach `node` to the last node visited in the tree.
                node->parent = *pos;

                if (this->cmp(node->value, (*pos)->value)) {
                    // Case 1: `node`'s value is less than `*pos`'s value.
                    // Visit the left subtree.
                    pos = &(*pos)->left;
                    is_new_max = false;
                } else if (this->cmp((*pos)->value, node->value)) {
                    // Case 2: `node`'s value is greater than `*pos`'s value.
                    // Visit the right subtree.
                    pos = &(*pos)->right;
                    is_new_min = false;
                } else {
                    // Case 3: `node`'s value equals `*pos`'s value.
                    // Detach `node`.
                    node->parent = nullptr;

                    // Return false (`node` wasn't inserted).
                    return std::make_pair(*pos, false);
                }
            }

            *pos = node;
            if (is_new_min) {
                this->min = node;
            }
            if (is_new_max) {
                this->max = node;
            }
            ++this->sz;
            return std::make_pair(node, true);
        }

        // Links `node` in as the left or right child of `parent`, which
        // must have no child on that side yet. A null `parent` means the
        // tree is empty and `node` becomes the root. Keeps the cached
        // minimum, maximum, and size up to date.
        constexpr void attach_node(
            struct node* const node,
            struct node* const parent,
            const bool as_left
        ) noexcept {
            node->parent = parent;
            node->left = node->right = nullptr;

            if (parent == nullptr) {
                this->root = this->min = this->max = node;
            } else if (as_left) {
                parent->left = node;
                if (parent == this->min) {
                    this->min = node;
                }
            } else {
                parent->right = node;
                if (parent == this->max) {
                    this->max = node;
                }
            }

            ++this->sz;
        }

        // Inserts `node`, using `hint` to skip the search from the root when
        // `node` belongs right next to it. Returns `node` if it was
        // inserted, or the node that already holds an equivalent value.
        [[nodiscard]]
        constexpr auto insert_node_at_hint(
            struct node* const hint,
            struct node* const node
        ) -> struct node* {
            const value_type& value = node->value;

            if (hint == nullptr) {
                // The hint is `end()`, so `node` belongs there if it comes
                // after the current maximum.
                if (
                    this->max != nullptr &&
                    this->cmp(this->max->value, value)
                ) {
                    this->attach_node(node, this->max, false);
                    return node;
                }
            } else if (this->cmp(value, hint->value)) {
                // `node` comes before `hint`. If it also comes after the
                // element before `hint`, it belongs between the two.
                struct node* const before = hint->inorder_predecessor();
                if (before == nullptr || this->cmp(before->value, value)) {
                    // Of two neighbors in a binary search tree, at least
                    // one has a free slot facing the other.
                    if (!hint->has_left()) {
                        this->attach_node(node, hint, true);
                    } else {
                        this->attach_node(node, before, false);
                    }
                    return node;
                }
            } else if (this->cmp(hint->value, value)) {
                // `node` comes after `hint`. If it also comes before the
                // element after `hint`, it belongs between the two.
                struct node* const after = hint->inorder_successor();
                if (after == nullptr || this->cmp(value, after->value)) {
                    if (!hint->has_right()) {
                        this->attach_node(node, hint, false);
                    } else {
                        this->attach_node(node, after, true);
                    }
                    return node;
                }
            } else {
                // `hint` already holds an equivalent value.
                return hint;
            }

            // The hint wasn't next to where `node` belongs, so search from
            // the root like `emplace()` does.
            return this->insert_node(node).first;
        }

        constexpr void transplant_node(
            struct node* const pos,
            struct node* const node
        ) noexcept {
            if (pos->is_root()) {
                this->root = node;
            } else if (pos == pos->parent->left) {
                pos->parent->left = node;
            } else {
                pos->parent->right = node;
            }

            if (node != nullptr) {
                node->parent = pos->parent;
            }
        }

        [[nodiscard]]
        constexpr auto extract_node(
            struct node* const node
        ) noexcept -> struct node* {
            // Update the cached min/max before the tree is restructured.
            if (node == this->min) {
                this->min = node->inorder_successor();
            }
            if (node == this->max) {
                this->max = node->inorder_predecessor();
            }

            if (!node->has_left()) {
                this->transplant_node(node, node->right);
            } else if (!node->has_right()) {
                this->transplant_node(node, node->left);
            } else {
                struct node* const successor = node->inorder_successor();

                if (node != successor->parent) {
                    this->transplant_node(successor, successor->right);
                    successor->right = node->right;
                    successor->right->parent = successor;
                }

                this->transplant_node(node, successor);
                successor->left = node->left;
                successor->left->parent = successor;
            }

            node->parent = node->left = node->right = nullptr;
            --this->sz;
            return node;
        }


        constexpr auto erase_node(
            struct node* const node
        ) noexcept -> struct node* {
            struct node* const next = node->inorder_successor();
            this->destroy_node(this->extract_node(node));
            return next;
        }

        [[nodiscard]]
        constexpr auto find_node(
            const value_type& value
        ) const -> struct node* {
            struct node* node = this->root;
            while (node != nullptr) {
                if (this->cmp(value, node->value)) {
                    node = node->left;
                } else if (this->cmp(node->value, value)) {
                    node = node->right;
                } else {
                    return node;
                }
            }

            return nullptr;
        }

        // Returns the first node whose value is not less than `value`, or
        // null if there isn't one. Walks down from the root once: each node
        // that qualifies is remembered before looking left for an earlier
        // one, and each node that doesn't sends the search right.
        [[nodiscard]]
        constexpr auto lower_bound_node(
            const value_type& value
        ) const -> struct node* {
            struct node* node = this->root;
            struct node* result = nullptr;
            while (node != nullptr) {
                if (!this->cmp(node->value, value)) {
                    result = node;
                    node = node->left;
                } else {
                    node = node->right;
                }
            }

            return result;
        }

        // Returns the first node whose value is greater than `value`, or
        // null if there isn't one. Walks down the same way as
        // `lower_bound_node()`, but a node equivalent to `value` doesn't
        // qualify.
        [[nodiscard]]
        constexpr auto upper_bound_node(
            const value_type& value
        ) const -> struct node* {
            struct node* node = this->root;
            struct node* result = nullptr;
            while (node != nullptr) {
                if (this->cmp(value, node->value)) {
                    result = node;
                    node = node->left;
                } else {
                    node = node->right;
                }
            }

            return result;
        }

    public:
        // ── iterator ────────────────────────────────────────────────────────
        class iterator {
        public:
            // ── Aliases ─────────────────────────────────────────────────────
            using iterator_category = std::bidirectional_iterator_tag;

            using iterator_concept = std::bidirectional_iterator_tag;

            using value_type = btree::value_type;

            using size_type = btree::size_type;

            using difference_type = btree::difference_type;

            using reference = const value_type&;

            using const_reference = const value_type&;

            using pointer = std::allocator_traits<
                btree::allocator_type
            >::const_pointer;

            using const_pointer = std::allocator_traits<
                btree::allocator_type
            >::const_pointer;

        private:
            // ── Friends ─────────────────────────────────────────────────────
            friend class btree;

            friend class const_iterator;

            // ── Fields ──────────────────────────────────────────────────────
            struct node* node;

            const btree* tree;

            // ── Constructors (Private) ──────────────────────────────────────
            constexpr iterator(
                struct node* const node,
                const btree* const tree
            ) noexcept : node(node), tree(tree) {}

        public:
            // ── Constructors (Public) ───────────────────────────────────────
            constexpr iterator() noexcept : node(nullptr), tree(nullptr) {}

            explicit constexpr iterator(
                btree& tree
            ) noexcept : node(tree.min), tree(std::addressof(tree)) {}

            constexpr iterator(const iterator&) noexcept = default;

            constexpr iterator(iterator&&) noexcept = default;

            // ── Destructor ──────────────────────────────────────────────────
            constexpr ~iterator() noexcept = default;

            // ── Overloaded Operators ────────────────────────────────────────
            constexpr auto operator=(
                const iterator&
            ) noexcept -> iterator& = default;

            constexpr auto operator=(
                iterator&&
            ) noexcept -> iterator& = default;

            [[nodiscard]]
            constexpr auto operator==(
                const iterator& other
            ) const noexcept -> bool {
                return this->node == other.node;
            }

            [[nodiscard]]
            constexpr auto operator*() const noexcept -> reference {
                return this->node->value;
            }

            [[nodiscard]]
            constexpr auto operator->() const noexcept -> pointer {
                return std::addressof(this->node->value);
            }

            constexpr auto operator++() noexcept -> iterator& {
                this->node = this->node->inorder_successor();
                return *this;
            }

            constexpr auto operator++(int) noexcept -> iterator {
                iterator tmp = *this;
                ++*this;
                return tmp;
            }

            constexpr auto operator--() noexcept -> iterator& {
                // Decrementing `end()` yields the maximum element.
                this->node = this->node == nullptr
                    ? this->tree->max
                    : this->node->inorder_predecessor();
                return *this;
            }

            constexpr auto operator--(int) noexcept -> iterator {
                iterator tmp = *this;
                --*this;
                return tmp;
            }

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto value() const noexcept -> std::optional<
                std::reference_wrapper<const value_type>
            > {
                if (this->node == nullptr) {
                    return std::nullopt;
                }
                return std::cref(this->node->value);
            }

            [[nodiscard]]
            constexpr auto has_value() const noexcept -> bool {
                return this->node != nullptr;
            }
        };

        // ── const_iterator ──────────────────────────────────────────────────
        class const_iterator {
        public:
            // ── Aliases ─────────────────────────────────────────────────────
            using iterator_category = std::bidirectional_iterator_tag;

            using iterator_concept = std::bidirectional_iterator_tag;

            using value_type = btree::value_type;

            using size_type = btree::size_type;

            using difference_type = btree::difference_type;

            using reference = const value_type&;

            using const_reference = const value_type&;

            using pointer = std::allocator_traits<
                btree::allocator_type
            >::const_pointer;

            using const_pointer = std::allocator_traits<
                btree::allocator_type
            >::const_pointer;

        private:
            // ── Friends ─────────────────────────────────────────────────────
            friend class btree;

            // ── Fields ──────────────────────────────────────────────────────
            struct node* node;

            const btree* tree;

            // ── Constructors (Private) ──────────────────────────────────────
            constexpr const_iterator(
                struct node* const node,
                const btree* const tree
            ) noexcept : node(node), tree(tree) {}

        public:
            // ── Constructors ────────────────────────────────────────────────
            constexpr const_iterator() noexcept : node(nullptr),
                                                  tree(nullptr) {}

            explicit constexpr const_iterator(
                const btree& tree
            ) noexcept : node(tree.min), tree(std::addressof(tree)) {}

            constexpr const_iterator(
                const iterator& it
            ) noexcept : node(it.node), tree(it.tree) {}

            constexpr const_iterator(const const_iterator&) noexcept = default;

            constexpr const_iterator(const_iterator&&) noexcept = default;

            // ── Destructor ──────────────────────────────────────────────────
            constexpr ~const_iterator() noexcept = default;

            // ── Overloaded Operators ────────────────────────────────────────
            constexpr auto operator=(
                const const_iterator&
            ) noexcept -> const_iterator& = default;

            constexpr auto operator=(
                const_iterator&&
            ) noexcept -> const_iterator& = default;

            [[nodiscard]]
            constexpr auto operator==(
                const const_iterator& other
            ) const noexcept -> bool {
                return this->node == other.node;
            }

            [[nodiscard]]
            constexpr auto operator*() const noexcept -> reference {
                return this->node->value;
            }

            [[nodiscard]]
            constexpr auto operator->() const noexcept -> pointer {
                return std::addressof(this->node->value);
            }

            constexpr auto operator++() noexcept -> const_iterator& {
                this->node = this->node->inorder_successor();
                return *this;
            }

            constexpr auto operator++(int) noexcept -> const_iterator {
                const_iterator tmp = *this;
                ++*this;
                return tmp;
            }

            constexpr auto operator--() noexcept -> const_iterator& {
                this->node = this->node == nullptr
                    ? this->tree->max
                    : this->node->inorder_predecessor();
                return *this;
            }

            constexpr auto operator--(int) noexcept -> const_iterator {
                const_iterator tmp = *this;
                --*this;
                return tmp;
            }

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto value() const noexcept -> std::optional<
                std::reference_wrapper<const value_type>
            > {
                if (this->node == nullptr) {
                    return std::nullopt;
                }
                return std::cref(this->node->value);
            }

            [[nodiscard]]
            constexpr auto has_value() const noexcept -> bool {
                return this->node != nullptr;
            }
        };

        // ── `node_type` ─────────────────────────────────────────────────────
        class node_type {
        public:
            // ── Aliases ─────────────────────────────────────────────────────
            using value_type = btree::value_type;

            using allocator_type = btree::node_allocator_type;

            using container_node_type = struct btree::node;

            using ator_traits = std::allocator_traits<allocator_type>;

            using reference = value_type&;

            using pointer = ator_traits::template rebind_traits<
                container_node_type
            >::pointer;

        private:
            // ── Friends ─────────────────────────────────────────────────────
            friend class btree;

            // ── Fields ──────────────────────────────────────────────────────
            pointer ptr;

            std::optional<allocator_type> alloc;

        public:
            // ── Constructors ────────────────────────────────────────────────
            constexpr node_type() noexcept : ptr(nullptr),
                                             alloc(std::nullopt) {}

            constexpr node_type(const node_type&) noexcept = delete;

            constexpr node_type(
                node_type&& other
            ) noexcept : ptr(std::move(other.ptr)),
                         alloc(std::move(other.alloc)) {
                other.ptr = nullptr;
                other.alloc = std::nullopt;
            }

            // ── Destructor ──────────────────────────────────────────────────
            constexpr ~node_type() noexcept { this->destroy(); }

        private:
            // ── Constructors (Private) ──────────────────────────────────────
            // Takes ownership of `ptr`, a node already unlinked from a tree,
            // along with the allocator that made it.
            constexpr node_type(
                const pointer ptr,
                const allocator_type& alloc
            ) noexcept : ptr(ptr), alloc(alloc) {}

            // ── Methods (Private) ───────────────────────────────────────────
            // Gives up ownership of the node without destroying it, leaving
            // the handle empty. Used when a tree takes the node over.
            [[nodiscard]]
            constexpr auto release() noexcept -> pointer {
                this->alloc.reset();
                return std::exchange(this->ptr, nullptr);
            }

            constexpr void destroy() noexcept {
                if (this->ptr != nullptr) {
                    ator_traits::destroy(
                        this->alloc.value(),
                        std::to_address(this->ptr)
                    );
                    ator_traits::deallocate(this->alloc.value(), this->ptr, 1);
                    this->ptr = nullptr;
                }
                this->alloc.reset();
            }

        public:
            // ── Overloaded Operators ────────────────────────────────────────
            constexpr auto operator=(
                const node_type&
            ) noexcept -> node_type& = delete;

            constexpr auto operator=(
                node_type&& rhs
            ) noexcept -> node_type& {
                if (this == std::addressof(rhs)) [[unlikely]] {
                    return *this;
                }

                this->destroy();

                this->ptr = std::exchange(rhs.ptr, nullptr);

                this->alloc = std::move(rhs.alloc);
                rhs.alloc = std::nullopt;

                return *this;
            }

            [[nodiscard]]
            constexpr auto operator==(
                const node_type& rhs
            ) const noexcept -> bool { return this->ptr == rhs.ptr; }

            [[nodiscard]]
            constexpr auto operator!=(
                const node_type& rhs
            ) const noexcept -> bool { return this->ptr != rhs.ptr; }

            [[nodiscard]]
            constexpr auto operator*() const noexcept -> reference {
                return this->ptr->value;
            }

            [[nodiscard]]
            explicit constexpr operator bool() const noexcept {
                return this->ptr != nullptr;
            }

            // ── Methods ─────────────────────────────────────────────────────
            [[nodiscard]]
            constexpr auto empty() const noexcept -> bool {
                return this->ptr == nullptr;
            }

            [[nodiscard]]
            constexpr auto value() const noexcept -> std::optional<
                std::reference_wrapper<value_type>
            > {
                if (this->ptr == nullptr) {
                    return std::nullopt;
                }
                return std::ref(this->ptr->value);
            }

            constexpr void swap(node_type& other) noexcept(
                ator_traits::propagate_on_container_swap::value ||
                ator_traits::is_always_equal::value
            ) {
                using std::swap;
                swap(this->ptr, other.ptr);
                swap(this->alloc, other.alloc);
            }
        };

        // ── insert_return_type ──────────────────────────────────────────────
        template<typename Iterator = iterator, typename NodeType = node_type>
        struct insert_return_type {
            // ── Fields ──────────────────────────────────────────────────────
            Iterator position;

            bool inserted;

            NodeType node;
        };

        // ── Constructors ────────────────────────────────────────────────────
        constexpr btree()
            : root(nullptr),
              min(nullptr),
              max(nullptr),
              sz(0),
              alloc(allocator_type()),
              cmp() {}

        explicit constexpr btree(
            const compare_type& comp,
            const allocator_type& alloc = allocator_type()
        ) : root(nullptr),
            min(nullptr),
            max(nullptr),
            sz(0),
            alloc(alloc),
            cmp(comp) {}

        explicit constexpr btree(
            const allocator_type& alloc
        ) : root(nullptr),
            min(nullptr),
            max(nullptr),
            sz(0),
            alloc(alloc),
            cmp() {}

        template<std::input_iterator InputIt>
        constexpr btree(
            const InputIt first,
            const InputIt last,
            const compare_type& comp = compare_type(),
            const allocator_type& alloc = allocator_type()
        ) : btree(comp, alloc) {
            for (InputIt it = first; it != last; ++it) {
                static_cast<void>(this->emplace(*it));
            }
        }

        template<std::input_iterator InputIt>
        constexpr btree(
            const InputIt first,
            const InputIt last,
            const allocator_type& alloc
        ) : btree(first, last, compare_type(), alloc) {}

        constexpr btree(
            const std::initializer_list<value_type> values,
            const compare_type& cmp = compare_type(),
            const allocator_type& alloc = allocator_type()
        ) : btree(values.begin(), values.end(), cmp, alloc) {}

        constexpr btree(
            const std::initializer_list<value_type> values,
            const allocator_type& alloc
        ) : btree(values.begin(), values.end(), compare_type(), alloc) {}

        template<std::ranges::input_range R> requires(
            std::convertible_to<std::ranges::range_reference_t<R>, value_type>
        )
        constexpr btree(
            std::from_range_t,
            R&& rg,
            const compare_type& comp = compare_type(),
            const allocator_type& alloc = allocator_type()
        ) : btree(comp, alloc) {
            for (auto&& value : rg) {
                static_cast<void>(
                    this->emplace(std::forward<decltype(value)>(value))
                );
            }
        }

        template<std::ranges::input_range R> requires(
            std::convertible_to<std::ranges::range_reference_t<R>, value_type>
        )
        constexpr btree(
            std::from_range_t,
            R&& rg,
            const allocator_type& alloc
        ) : btree(
                std::from_range,
                std::forward<R>(rg),
                compare_type(),
                alloc
        ) {}

        constexpr btree(
            const btree& other
        ) : btree(
            other,
            ator_traits::select_on_container_copy_construction(
                other.get_allocator()
            )
        ) {}

        constexpr btree(
            btree&& other
        ) noexcept : root(std::exchange(other.root, nullptr)),
                     min(std::exchange(other.min, nullptr)),
                     max(std::exchange(other.max, nullptr)),
                     sz(std::exchange(other.sz, 0)),
                     alloc(std::move(other.alloc)),
                     cmp(std::move(other.cmp)) {}

        constexpr btree(
            const btree& other,
            const std::type_identity_t<allocator_type>& alloc
        ) : btree(other.cmp, alloc) {
            for (const value_type& value : other) {
                static_cast<void>(this->emplace(value));
            }
        }

        constexpr btree(
            btree&& other,
            const std::type_identity_t<allocator_type>& alloc
        ) : btree(other.cmp, alloc) {
            if (this->alloc == other.alloc) {
                this->root = std::exchange(other.root, nullptr);
                this->min = std::exchange(other.min, nullptr);
                this->max = std::exchange(other.max, nullptr);
                this->sz = std::exchange(other.sz, 0);
            } else {
                // Iterators only give read access, so walk the nodes to move
                // each element out. `other` is cleared straight after.
                for (
                    struct node* node = other.min;
                    node != nullptr;
                    node = node->inorder_successor()
                ) {
                    static_cast<void>(this->emplace(std::move(node->value)));
                }
                other.clear();
            }
        }

        // ── Destructor ──────────────────────────────────────────────────────
        constexpr ~btree() noexcept { this->clear(); }

        // ── Overloaded Operators ────────────────────────────────────────────
        constexpr auto operator=(const btree& other) -> btree& {
            // Protect against self-assignment.
            if (this == std::addressof(other)) [[unlikely]] {
                return *this;
            }

            // Free all nodes owned by `*this`.
            this->clear();

            if constexpr (
                ator_traits::propagate_on_container_copy_assignment::value
            ) {
                this->alloc = other.alloc;
            }

            this->cmp = other.cmp;

            for (const_reference value : other) {
                static_cast<void>(this->emplace(value));
            }

            return *this;
        }

        constexpr auto operator=(btree&& other) noexcept(
            ator_traits::is_always_equal::value &&
            std::is_nothrow_move_assignable_v<compare_type>
        ) -> btree& {
            // Protect against self-moving.
            if (this == std::addressof(other)) [[unlikely]] {
                return *this;
            }

            // Free all nodes owned by `*this`.
            this->clear();

            this->cmp = std::move(other.cmp);

            if constexpr (
                ator_traits::propagate_on_container_move_assignment::value
            ) {
                this->alloc = std::move(other.alloc);
            }

            if (
                ator_traits::propagate_on_container_move_assignment::value ||
                this->alloc == other.alloc
            ) {
                this->root = std::exchange(other.root, nullptr);
                this->min = std::exchange(other.min, nullptr);
                this->max = std::exchange(other.max, nullptr);
                this->sz = std::exchange(other.sz, 0);
            } else {
                // Iterators only give read access, so walk the nodes to move
                // each element out. `other` is cleared straight after.
                for (
                    struct node* node = other.min;
                    node != nullptr;
                    node = node->inorder_successor()
                ) {
                    static_cast<void>(this->emplace(std::move(node->value)));
                }
                other.clear();
            }

            return *this;
        }

        constexpr auto operator=(
            const std::initializer_list<value_type> values
        ) -> btree& {
            // Free all nodes owned by `*this`.
            this->clear();

            // Construct a node for each value in `values`
            // and insert the node into '*this'.
            for (const_reference value : values) {
                static_cast<void>(this->emplace(value));
            }

            return *this;
        }

        // ── Methods ─────────────────────────────────────────────────────────
        [[nodiscard]]
        constexpr auto get_allocator() const noexcept -> allocator_type {
            return allocator_type(this->alloc);
        }

        [[nodiscard]]
        constexpr auto size() const noexcept -> size_type { return this->sz; }

        [[nodiscard]]
        constexpr auto max_size() const noexcept -> size_type {
             return std::min<size_type>(
                node_ator_traits::max_size(this->alloc),
                static_cast<size_type>(
                    std::numeric_limits<difference_type>::max()
                )
            );
        }

        [[nodiscard]]
        constexpr auto empty() const noexcept -> bool {
            return this->root == nullptr;
        }

        template<typename... Args>
        constexpr auto emplace(Args&&... args) -> std::pair<iterator, bool> {
            struct node* const node = this->construct_node(
                std::in_place,
                std::forward<Args>(args)...
            );

            std::pair<struct node*, bool> result;
            try {
                result = this->insert_node(node);
            } catch (...) {
                this->destroy_node(node);
                throw;
            }

            if (!result.second) {
                this->destroy_node(node);
            }

            return {iterator(result.first, this), result.second};
        }

        template<typename... Args>
        constexpr auto emplace_hint(
            const_iterator hint,
            Args&&... args
        ) -> iterator {
            struct node* const node = this->construct_node(
                std::in_place,
                std::forward<Args>(args)...
            );

            struct node* position;
            try {
                position = this->insert_node_at_hint(hint.node, node);
            } catch (...) {
                this->destroy_node(node);
                throw;
            }

            if (position != node) {
                // An equivalent element was already in the tree.
                this->destroy_node(node);
            }

            return iterator(position, this);
        }

        constexpr auto insert(
            const_reference value
        ) -> std::pair<iterator, bool> {
            return this->emplace(value);
        }

        constexpr auto insert(
            value_type&& value
        ) -> std::pair<iterator, bool> {
            return this->emplace(std::move(value));
        }

        constexpr auto insert(
            const_iterator pos,
            const_reference value
        ) -> iterator {
            return this->emplace_hint(pos, value);
        }

        constexpr auto insert(
            const_iterator pos,
            value_type&& value
        ) -> iterator {
            return this->emplace_hint(pos, std::move(value));
        }

        template<std::input_iterator InputIt>
        constexpr void insert(const InputIt first, const InputIt last) {
            for (InputIt it = first; it != last; ++it) {
                static_cast<void>(this->emplace(*it));
            }
        }

        constexpr void insert(
            const std::initializer_list<value_type> values
        ) {
            for (const_reference value : values) {
                static_cast<void>(this->emplace(value));
            }
        }

        constexpr auto insert(
            node_type&& node_handle
        ) -> struct insert_return_type<> {
            // An empty handle has nothing to insert.
            if (node_handle.empty()) {
                return {
                    .position = this->end(),
                    .inserted = false,
                    .node = node_type()
                };
            }

            // Link the handle's node in directly; no new node is made. If
            // the comparator throws, the handle still owns its node.
            const auto [position, inserted] = this->insert_node(
                std::to_address(node_handle.ptr)
            );

            if (inserted) {
                static_cast<void>(node_handle.release());
                return {
                    .position = iterator(position, this),
                    .inserted = true,
                    .node = node_type()
                };
            }

            // An equivalent element is already in the tree, so the node is
            // handed back.
            return {
                .position = iterator(position, this),
                .inserted = false,
                .node = std::move(node_handle)
            };
        }

        constexpr auto insert(
            const_iterator pos,
            node_type&& node_handle
        ) -> iterator {
            // An empty handle has nothing to insert.
            if (node_handle.empty()) {
                return this->end();
            }

            struct node* const node = std::to_address(node_handle.ptr);
            struct node* const position = this->insert_node_at_hint(
                pos.node,
                node
            );

            // If an equivalent element was already there, the handle keeps
            // its node.
            if (position == node) {
                static_cast<void>(node_handle.release());
            }

            return iterator(position, this);
        }

        template<std::ranges::input_range R> requires(
            std::convertible_to<std::ranges::range_reference_t<R>, value_type>
        )
        constexpr void insert_range(R&& rg) {
            for (auto&& value : rg) {
                static_cast<void>(
                    this->emplace(std::forward<decltype(value)>(value))
                );
            }
        }

        constexpr auto erase(iterator pos) -> iterator requires(
            !std::same_as<iterator, const_iterator>
        ) {
            return this->erase(const_iterator(pos));
        }

        constexpr auto erase(const_iterator pos) -> iterator {
            return iterator(this->erase_node(pos.node), this);
        }

        constexpr auto erase(
            const_iterator first,
            const_iterator last
        ) -> iterator {
            if (first == this->cbegin() && last == this->cend()) {
                this->clear();
                return this->end();
            }

            struct node* node = first.node;
            while (node != last.node) {
                node = this->erase_node(node);
            }
            return iterator(node, this);
        }

        constexpr auto begin() noexcept -> iterator {
            return iterator(this->min, this);
        }

        [[nodiscard]]
        constexpr auto begin() const noexcept -> const_iterator {
            return const_iterator(this->min, this);
        }

        [[nodiscard]]
        constexpr auto cbegin() const noexcept -> const_iterator {
            return const_iterator(this->min, this);
        }

        constexpr auto rbegin() noexcept -> reverse_iterator {
            return reverse_iterator(this->end());
        }

        [[nodiscard]]
        constexpr auto rbegin() const noexcept -> const_reverse_iterator {
            return const_reverse_iterator(this->cend());
        }

        [[nodiscard]]
        constexpr auto crbegin() const noexcept -> const_reverse_iterator {
            return const_reverse_iterator(this->cend());
        }

        constexpr auto end() noexcept -> iterator {
            return iterator(nullptr, this);
        }

        [[nodiscard]]
        constexpr auto end() const noexcept -> const_iterator {
            return const_iterator(nullptr, this);
        }

        [[nodiscard]]
        constexpr auto cend() const noexcept -> const_iterator {
            return const_iterator(nullptr, this);
        }

        constexpr auto rend() noexcept -> reverse_iterator {
            return reverse_iterator(this->begin());
        }

        [[nodiscard]]
        constexpr auto rend() const noexcept -> const_reverse_iterator {
            return const_reverse_iterator(this->begin());
        }

        [[nodiscard]]
        constexpr auto crend() const noexcept -> const_reverse_iterator {
            return const_reverse_iterator(this->begin());
        }

        constexpr void clear() noexcept {
            struct node* node = this->root;
            while (node != nullptr) {
                if (node->has_left()) {
                    node = node->left;
                } else if (node->has_right()) {
                    node = node->right;
                } else {
                    struct node* const parent = node->parent;
                    if (parent != nullptr) {
                        if (node == parent->left) {
                            parent->left = nullptr;
                        } else {
                            parent->right = nullptr;
                        }
                    }

                    this->destroy_node(node);
                    node = parent;
                }
            }

            this->root = this->min = this->max = nullptr;
            this->sz = 0;
        }

        constexpr void swap(btree& other) noexcept(
            std::allocator_traits<allocator_type>::is_always_equal::value &&
            std::is_nothrow_swappable_v<compare_type>
        ) {
            // Do nothing if `this` and `&other` point to the same instance.
            if (this == std::addressof(other)) [[unlikely]] {
                return;
            }

            std::swap(this->root, other.root);
            std::swap(this->min, other.min);
            std::swap(this->max, other.max);
            std::swap(this->sz, other.sz);
            std::swap(this->cmp, other.cmp);

            if constexpr (
                ator_traits::propagate_on_container_swap::value
            ) {
                std::swap(this->alloc, other.alloc);
            }
        }

        constexpr auto extract(const_iterator position) -> node_type {
            return node_type(this->extract_node(position.node), this->alloc);
        }

        template<typename C2>
        constexpr void merge(btree<value_type, C2, Allocator>& other) {
            if constexpr (std::same_as<C2, compare_type>) {
                if (this == std::addressof(other)) [[unlikely]] {
                    return;
                }
            }

            struct node* node = other.min;
            while (node != nullptr) {
                // Find the next node first: `extract_node()` relinks
                // `source`, but never moves or frees any other node.
                struct node* const next = node->inorder_successor();

                // Find where `node` belongs here before unlinking it, so an
                // element with an equivalent value stays in `source`.
                struct node* parent = nullptr;
                bool as_left = false;
                bool duplicate = false;
                for (struct node* current = this->root; current != nullptr;) {
                    parent = current;
                    if (this->cmp(node->value, current->value)) {
                        as_left = true;
                        current = current->left;
                    } else if (this->cmp(current->value, node->value)) {
                        as_left = false;
                        current = current->right;
                    } else {
                        duplicate = true;
                        break;
                    }
                }

                if (!duplicate) {
                    this->attach_node(
                        other.extract_node(node),
                        parent,
                        as_left
                    );
                }

                node = next;
            }
        }

        template<typename C2>
        constexpr void merge(btree<value_type, C2, Allocator>&& other) {
            this->merge(other);
        }

        constexpr auto find(const_reference value) noexcept -> iterator {
            if (this->empty()) [[unlikely]] {
                return this->end();
            }

            struct node* const node = this->find_node(value);
            if (node == nullptr) {
                return this->end();
            }

            return iterator(node, this);
        }

        [[nodiscard]]
        constexpr auto find(
            const_reference value
        ) const noexcept -> const_iterator {
            if (this->empty()) [[unlikely]] {
                return this->end();
            }

            struct node* const node = this->find_node(value);
            if (node == nullptr) {
                return this->end();
            }

            return const_iterator(node, this);
        }

        [[nodiscard]]
        constexpr auto contains(const_reference value) const -> bool {
            // Follow the one path down from the root that `value` would
            // take if it were inserted.
            const struct node* node = this->root;
            while (node != nullptr) {
                if (this->cmp(value, node->value)) {
                    node = node->left;
                } else if (this->cmp(node->value, value)) {
                    node = node->right;
                } else {
                    // Neither comes before the other, so they're equivalent.
                    return true;
                }
            }

            return false;
        }

        [[nodiscard]]
        constexpr auto lower_bound(const_reference value) -> iterator {
            return iterator(this->lower_bound_node(value), this);
        }

        [[nodiscard]]
        constexpr auto lower_bound(
            const_reference value
        ) const -> const_iterator {
            return const_iterator(this->lower_bound_node(value), this);
        }

        [[nodiscard]]
        constexpr auto upper_bound(const_reference value) -> iterator {
            return iterator(this->upper_bound_node(value), this);
        }

        [[nodiscard]]
        constexpr auto upper_bound(
            const_reference value
        ) const -> const_iterator {
            return const_iterator(this->upper_bound_node(value), this);
        }

        // TODO: Need to test
        [[nodiscard]]
        constexpr auto comp() const -> compare_type { return this->cmp; }

        // TODO: Need to test
        [[nodiscard]]
        constexpr auto minimum() const noexcept -> std::optional<
            std::reference_wrapper<const value_type>
        > {
            if (this->min == nullptr) {
                return std::nullopt;
            }
            return std::cref(this->min->value);
        }

        // TODO: Need to test
        [[nodiscard]]
        constexpr auto maximum() const noexcept -> std::optional<
            std::reference_wrapper<const value_type>
        > {
            if (this->max == nullptr) {
                return std::nullopt;
            }
            return std::cref(this->max->value);
        }
    };

    // ── Deduction Guides ────────────────────────────────────────────────────
    template<
        std::input_iterator InputIt,
        typename Comp = std::less<std::iter_value_t<InputIt>>,
        typename Alloc = std::allocator<std::iter_value_t<InputIt>>
    > requires(
        !requires(Comp& comp, std::size_t n) {
            typename Comp::value_type;
            comp.deallocate(comp.allocate(n), n);
        } &&
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(
        InputIt,
        InputIt,
        Comp = Comp(),
        Alloc = Alloc()
    ) -> btree<std::iter_value_t<InputIt>, Comp, Alloc>;

    template<
        typename T,
        typename Comp = std::less<T>,
        typename Alloc = std::allocator<T>
    > requires(
        !requires(Comp& comp, std::size_t n) {
            typename Comp::value_type;
            comp.deallocate(comp.allocate(n), n);
        } &&
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(
        std::initializer_list<T>,
        Comp = Comp(),
        Alloc = Alloc()
    ) -> btree<T, Comp, Alloc>;

    template<std::input_iterator InputIt, typename Alloc> requires(
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(
        InputIt,
        InputIt,
        Alloc
    ) -> btree<
        std::iter_value_t<InputIt>,
        std::less<std::iter_value_t<InputIt>>,
        Alloc
    >;

    template<typename T, typename Alloc> requires(
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(std::initializer_list<T>, Alloc) -> btree<T, std::less<T>, Alloc>;

    template<
        std::ranges::input_range R,
        typename Comp = std::less<std::ranges::range_value_t<R>>,
        typename Alloc = std::allocator<std::ranges::range_value_t<R>>
    > requires(
        !requires(Comp& comp, std::size_t n) {
            typename Comp::value_type;
            comp.deallocate(comp.allocate(n), n);
        } &&
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(
        std::from_range_t,
        R&&,
        Comp = Comp(),
        Alloc = Alloc()
    ) -> btree<std::ranges::range_value_t<R>, Comp, Alloc>;

    template<std::ranges::input_range R, typename Alloc> requires(
        requires(Alloc& alloc, std::size_t n) {
            typename Alloc::value_type;
            alloc.deallocate(alloc.allocate(n), n);
        }
    )
    btree(
        std::from_range_t,
        R&&,
        Alloc
    ) -> btree<
        std::ranges::range_value_t<R>,
        std::less<std::ranges::range_value_t<R>>,
        Alloc
    >;

    // ── Operators ───────────────────────────────────────────────────────────
    template<typename T, typename Compare, typename Allocator>
    [[nodiscard]]
    constexpr auto operator==(
        const btree<T, Compare, Allocator>& lhs,
        const btree<T, Compare, Allocator>& rhs
    ) -> bool {
        return lhs.size() == rhs.size() &&
        std::equal(lhs.begin(), lhs.end(), rhs.begin());
    }

    template<typename T, typename Compare, typename Allocator>
        requires requires(const T& value) {
            { value < value } -> std::convertible_to<bool>;
            { !(value < value) } -> std::convertible_to<bool>;
        }
    [[nodiscard]] constexpr auto operator<=>(
        const btree<T, Compare, Allocator>& lhs,
        const btree<T, Compare, Allocator>& rhs
    ) {
        return std::lexicographical_compare_three_way(
            lhs.begin(),
            lhs.end(),
            rhs.begin(),
            rhs.end(),
            [](const T& left, const T& right) {
                if constexpr (std::three_way_comparable<T>) {
                    return left <=> right;
                } else {
                    if (left < right) {
                        return std::weak_ordering::less;
                    }

                    if (right < left) {
                        return std::weak_ordering::greater;
                    }

                    return std::weak_ordering::equivalent;
                }
            }
        );
    }

    // ── Functions ───────────────────────────────────────────────────────────
    // TODO: Need to implement
    template<typename T, typename Comp, typename Alloc>
    constexpr void swap(
        btree<T, Comp, Alloc>& lhs,
        btree<T, Comp, Alloc>& rhs
    ) noexcept(noexcept(lhs.swap(rhs)));

    // TODO: Need to implement
    template<typename T, typename Comp, typename Alloc, typename U = T>
    constexpr btree<T, Comp, Alloc>::size_type erase(
        btree<T, Comp, Alloc>& tree,
        const U& value
    );

    // TODO: Need to implement
    template<typename T, typename Comp, typename Alloc, typename Pred>
    constexpr btree<T, Comp, Alloc>::size_type erase_if(
        btree<T, Comp, Alloc>& tree,
        Pred pred
    );
} // namespace collections

#endif // #ifndef COLLECTIONS_BTREE_HPP
