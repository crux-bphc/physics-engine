/**
 * @file flat_vector.h
 * @brief Implementation and header for flat_vector
 * @details Templated k-dimensional vector allocated contiguously in memory and
 * indexed via std::mdspan.
 * @see std::vector
 * @author tacoearth
 */

#ifndef CORE_FLAT_VECTOR_H
#define CORE_FLAT_VECTOR_H

#include "aligned_allocator.h"
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <mdspan>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

/**
 * @namespace core::container
 * @brief Thread-safe containers, data structures and algorithms to be used by
 * the core.
 */
namespace core::container {

template <typename T, std::size_t dimension,
          class allocator = core::container::aligned_allocator<T>>
struct flat_vector {
  static_assert(dimension > 0, "flat_vector dimension must be at least 1");

public:
  // Standard container type aliases
  using value_type = T;

  using reference = T &;
  using const_reference = const T &;

  using pointer = T *;
  using const_pointer = const T *;

  using iterator = pointer;
  using const_iterator = const_pointer;
  using reverse_iterator = std::reverse_iterator<iterator>;
  using const_reverse_iterator = std::reverse_iterator<const_iterator>;

  using allocator_type = allocator;
  using alloc_traits = std::allocator_traits<allocator>;
  using size_type = typename alloc_traits::size_type;
  using difference_type = typename alloc_traits::difference_type;

  using extents_type =
      std::dextents<size_type, dimension>; /**< Dynamic k-dimensional shape */
  using view_type = std::mdspan<T, extents_type>; /**< Mutable mdspan view */
  using const_view_type =
      std::mdspan<const T, extents_type>; /**< Const mdspan view */

private:
  struct uninitialized_tag {};
  struct no_fill_tag {};

  [[no_unique_address]] allocator alloc{};
  pointer begin_ptr = nullptr;
  pointer end_ptr = nullptr;
  pointer capacity_ptr = nullptr;
  view_type view{};

public:
  /**
   * @brief Default constructor
   * @details Constructs an empty flat_vector with a default-constructed
   * allocator.
   */
  flat_vector() noexcept(std::is_nothrow_default_constructible_v<allocator>) =
      default;

  /**
   * @brief Allocator constructor
   * @details Constructs an empty flat_vector using the given allocator.
   *
   * @param [in] a Allocator instance to use
   */
  explicit flat_vector(const allocator &a) noexcept : alloc(a) {}

  /**
   * @brief Extents constructor
   * @details Allocates and default-constructs elements for the given extents.
   *
   * @param [in] ext Shape extents of the container
   * @param [in] a Allocator instance to use
   */
  explicit flat_vector(const extents_type &ext,
                       const allocator &a = allocator())
      : alloc(a) {
    const size_type n = checked_extents_size(ext);
    begin_ptr = allocate_buffer(n);
    end_ptr = begin_ptr;
    capacity_ptr = begin_ptr + n;
    view = view_type(begin_ptr, ext);
    try {
      append_constructed(n);
    } catch (...) {
      reset();
      throw;
    }
  }

  /**
   * @brief Fill constructor
   * @details Allocates and fills the container with copies of value for the
   * given extents.
   *
   * @param [in] ext Shape extents of the container
   * @param [in] value Value to copy into each element
   * @param [in] a Allocator instance to use
   */
  flat_vector(const extents_type &ext, const T &value,
              const allocator &a = allocator())
      : alloc(a) {
    const size_type n = checked_extents_size(ext);
    begin_ptr = allocate_buffer(n);
    end_ptr = begin_ptr;
    capacity_ptr = begin_ptr + n;
    view = view_type(begin_ptr, ext);
    try {
      append_constructed(n, value);
    } catch (...) {
      reset();
      throw;
    }
  }

  /**
   * @brief 1D fill constructor
   * @details Allocates and fills a 1D container with count copies of value.
   * Available only when dimension is 1.
   *
   * @param [in] count Number of elements
   * @param [in] value Value to copy into each element
   * @param [in] a Allocator instance to use
   */
  flat_vector(size_type count, const T &value,
              const allocator &a = allocator())
    requires(dimension == 1)
      : flat_vector(extents_type{count}, value, a) {}

  /**
   * @brief Variadic extents constructor
   * @details Allocates and default-constructs elements for the given dimension
   * extents.
   *
   * @param [in] extents Extent size along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  explicit flat_vector(idx_list... extents)
      : flat_vector(make_checked_extents(extents...)) {}

  /**
   * @brief Allocator-extended copy constructor
   * @details Copies elements and extents from other using the provided
   * allocator.
   *
   * @param [in] other Container to copy from
   * @param [in] a Allocator instance to use
   */
  flat_vector(const flat_vector &other, const allocator &a) : alloc(a) {
    const size_type n = other.size();
    begin_ptr = allocate_buffer(n);
    end_ptr = begin_ptr;
    capacity_ptr = begin_ptr + n;
    view = view_type(begin_ptr, other.view.extents());
    try {
      for (const_pointer src = other.begin_ptr; src != other.end_ptr; ++src) {
        alloc_traits::construct(alloc, end_ptr, *src);
        ++end_ptr;
      }
    } catch (...) {
      reset();
      throw;
    }
  }

  /**
   * @brief Copy constructor
   * @details Copies elements and extents from another flat_vector.
   */
  flat_vector(const flat_vector &other)
      : flat_vector(other, alloc_traits::select_on_container_copy_construction(
                               other.alloc)) {}

  /**
   * @brief Move constructor
   * @details Transfers ownership of the buffer and extents from another
   * flat_vector.
   */
  flat_vector(flat_vector &&other) noexcept
      : alloc(std::move(other.alloc)),
        begin_ptr(std::exchange(other.begin_ptr, nullptr)),
        end_ptr(std::exchange(other.end_ptr, nullptr)),
        capacity_ptr(std::exchange(other.capacity_ptr, nullptr)),
        view(std::exchange(other.view, view_type{})) {}

  /**
   * @brief Destructor
   * @details Destroys all elements and deallocates the underlying buffer.
   */
  ~flat_vector() noexcept { reset(); }

  /**
   * @brief Copy assignment operator
   * @details Replaces contents with a copy of another flat_vector.
   */
  flat_vector &operator=(const flat_vector &other) {
    if (this == &other) {
      return *this;
    }
    if constexpr (alloc_traits::propagate_on_container_copy_assignment::value) {
      flat_vector tmp(other, other.alloc);
      reset();
      alloc = other.alloc;
      steal(tmp);
    } else {
      flat_vector tmp(other, alloc);
      reset();
      steal(tmp);
    }
    return *this;
  }

  /**
   * @brief Move assignment operator
   * @details Replaces contents by moving from another flat_vector.
   */
  flat_vector &operator=(flat_vector &&other) noexcept(
      alloc_traits::propagate_on_container_move_assignment::value ||
      alloc_traits::is_always_equal::value) {
    if (this == &other) {
      return *this;
    }

    if constexpr (alloc_traits::propagate_on_container_move_assignment::value) {
      reset();
      alloc = std::move(other.alloc);
      steal(other);
    } else if constexpr (alloc_traits::is_always_equal::value) {
      reset();
      steal(other);
    } else if (alloc == other.alloc) {
      reset();
      steal(other);
    } else {
      flat_vector tmp(uninitialized_tag{}, other.size(), other.view.extents(),
                      alloc);
      for (pointer src = other.begin_ptr; src != other.end_ptr; ++src) {
        alloc_traits::construct(tmp.alloc, tmp.end_ptr, std::move(*src));
        ++tmp.end_ptr;
      }
      reset();
      steal(tmp);
    }
    return *this;
  }

  /**
   * @brief Get allocator
   * @return Copy of the allocator
   */
  allocator_type get_allocator() const noexcept { return alloc; }

  /**
   * @brief Unchecked element access
   * @details Accesses the element at the given indices without bounds checking.
   *
   * @return Reference to the element
   * @param [in] indices Coordinates along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  reference operator[](idx_list... indices) noexcept {
    return view[static_cast<size_type>(indices)...];
  }

  /**
   * @brief Unchecked const element access
   * @details Accesses the element at the given indices without bounds checking.
   *
   * @return Const reference to the element
   * @param [in] indices Coordinates along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  const_reference operator[](idx_list... indices) const noexcept {
    return view[static_cast<size_type>(indices)...];
  }

  /**
   * @brief Bounds-checked element access
   * @details Throws std::out_of_range if any index is out of bounds.
   *
   * @return Reference to the element
   * @param [in] indices Coordinates along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  reference at(idx_list... indices) {
    check_bounds(indices...);
    return view[static_cast<size_type>(indices)...];
  }

  /**
   * @brief Bounds-checked const element access
   * @details Throws std::out_of_range if any index is out of bounds.
   *
   * @return Const reference to the element
   * @param [in] indices Coordinates along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  const_reference at(idx_list... indices) const {
    check_bounds(indices...);
    return view[static_cast<size_type>(indices)...];
  }

  /**
   * @brief Access first element
   * @return Reference to the first element
   */
  reference front() noexcept { return *begin_ptr; }

  /**
   * @brief Access first element
   * @return Const reference to the first element
   */
  const_reference front() const noexcept { return *begin_ptr; }

  /**
   * @brief Access last element
   * @return Reference to the last element
   */
  reference back() noexcept { return *(end_ptr - 1); }

  /**
   * @brief Access last element
   * @return Const reference to the last element
   */
  const_reference back() const noexcept { return *(end_ptr - 1); }

  /**
   * @brief Get raw buffer pointer
   * @return Pointer to the underlying contiguous storage
   */
  pointer data() noexcept { return begin_ptr; }

  /**
   * @brief Get raw buffer pointer
   * @return Const pointer to the underlying contiguous storage
   */
  const_pointer data() const noexcept { return begin_ptr; }

  /**
   * @brief Get mdspan view
   * @return Mutable mdspan view of the container
   */
  view_type as_mdspan() noexcept { return view; }

  /**
   * @brief Get const mdspan view
   * @return Const mdspan view of the container
   */
  const_view_type as_mdspan() const noexcept {
    return const_view_type(begin_ptr, view.extents());
  }

  // Iterators

  /**
   * @brief Iterator to beginning
   * @return Iterator to the first element
   */
  iterator begin() noexcept { return begin_ptr; }

  /**
   * @brief Const iterator to beginning
   * @return Const iterator to the first element
   */
  const_iterator begin() const noexcept { return begin_ptr; }

  /**
   * @brief Iterator to end
   * @return Iterator past the last element
   */
  iterator end() noexcept { return end_ptr; }

  /**
   * @brief Const iterator to end
   * @return Const iterator past the last element
   */
  const_iterator end() const noexcept { return end_ptr; }

  /**
   * @brief Const iterator to beginning
   * @return Const iterator to the first element
   */
  const_iterator cbegin() const noexcept { return begin_ptr; }

  /**
   * @brief Const iterator to end
   * @return Const iterator past the last element
   */
  const_iterator cend() const noexcept { return end_ptr; }

  /**
   * @brief Reverse iterator to beginning
   * @return Reverse iterator to the last element
   */
  reverse_iterator rbegin() noexcept { return reverse_iterator(end_ptr); }

  /**
   * @brief Const reverse iterator to beginning
   * @return Const reverse iterator to the last element
   */
  const_reverse_iterator rbegin() const noexcept {
    return const_reverse_iterator(end_ptr);
  }

  /**
   * @brief Reverse iterator to end
   * @return Reverse iterator before the first element
   */
  reverse_iterator rend() noexcept { return reverse_iterator(begin_ptr); }

  /**
   * @brief Const reverse iterator to end
   * @return Const reverse iterator before the first element
   */
  const_reverse_iterator rend() const noexcept {
    return const_reverse_iterator(begin_ptr);
  }

  /**
   * @brief Const reverse iterator to beginning
   * @return Const reverse iterator to the last element
   */
  const_reverse_iterator crbegin() const noexcept {
    return const_reverse_iterator(end_ptr);
  }

  /**
   * @brief Const reverse iterator to end
   * @return Const reverse iterator before the first element
   */
  const_reverse_iterator crend() const noexcept {
    return const_reverse_iterator(begin_ptr);
  }

  // Capacity & shape

  /**
   * @brief Check if empty
   * @return True if the container has no elements
   */
  bool empty() const noexcept { return begin_ptr == end_ptr; }

  /**
   * @brief Get element count
   * @return Total number of elements
   */
  size_type size() const noexcept {
    return static_cast<size_type>(end_ptr - begin_ptr);
  }

  /**
   * @brief Get allocated capacity
   * @return Number of elements the current buffer can hold
   */
  size_type capacity() const noexcept {
    return static_cast<size_type>(capacity_ptr - begin_ptr);
  }

  /**
   * @brief Get maximum size
   * @return Maximum number of elements the container can safely hold
   */
  size_type max_size() const noexcept {
    const size_type diff_max =
        static_cast<size_type>(std::numeric_limits<difference_type>::max()) /
        sizeof(T);
    return std::min(alloc_traits::max_size(alloc), diff_max);
  }

  /**
   * @brief Get number of dimensions
   * @return Dimensionality of the container
   */
  static constexpr size_type rank() noexcept { return dimension; }

  /**
   * @brief Get shape extents
   * @return Reference to the current extents
   */
  const extents_type &extents() const noexcept { return view.extents(); }

  /**
   * @brief Get extent along a dimension
   *
   * @return Extent size at the given dimension
   * @param [in] dim Dimension index
   */
  size_type extent(size_type dim) const noexcept { return view.extent(dim); }

  /**
   * @brief Reserve buffer capacity
   * @details Allocates space for at least new_capacity elements without
   * changing size.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_capacity Minimum capacity to reserve
   */
  void reserve(size_type new_capacity) {
    if (new_capacity > max_size()) {
      throw std::length_error("flat_vector::reserve exceeds max_size");
    }
    if (new_capacity > capacity()) {
      reallocate(new_capacity);
    }
  }

  /**
   * @brief Reduce capacity to fit size
   * @details Reallocates the buffer to match the current number of elements.
   *
   * @par Returns
   *  Nothing.
   */
  void shrink_to_fit() {
    if (size() < capacity()) {
      reallocate(size());
    }
  }

  /**
   * @brief Clear container
   * @details Destroys all elements and resets extents to zero without
   * deallocating capacity.
   *
   * @par Returns
   *  Nothing.
   */
  void clear() noexcept {
    destroy_range(begin_ptr, end_ptr);
    end_ptr = begin_ptr;
    view = view_type(begin_ptr, extents_type{});
  }

  /**
   * @brief Resize container
   * @details Changes extents and default-constructs any newly added elements.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_extents Target shape extents
   */
  void resize(const extents_type &new_extents) { resize_impl(new_extents); }

  /**
   * @brief Resize container with fill value
   * @details Changes extents and fills any newly added elements with value.
   * Does not copy value when no new elements are constructed.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_extents Target shape extents
   * @param [in] value Value used to initialize new elements
   */
  void resize(const extents_type &new_extents, const T &value) {
    if (new_extents == view.extents()) {
      return;
    }
    if (!needs_fill(view.extents(), new_extents)) {
      resize_impl(new_extents, no_fill_tag{});
      return;
    }
    const T copy = value;
    resize_impl(new_extents, copy);
  }

  /**
   * @brief Resize container using variadic extents
   * @details Changes extents and default-constructs any newly added elements.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_extents Target extent along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  void resize(idx_list... new_extents) {
    resize_impl(make_checked_extents(new_extents...));
  }

  /**
   * @brief Resize 1D container with fill value
   * @details Available only when dimension is 1.
   *
   * @par Returns
   *  Nothing.
   * @param [in] count New element count
   * @param [in] value Value used to initialize new elements
   */
  void resize(size_type count, const T &value)
    requires(dimension == 1)
  {
    resize(extents_type{count}, value);
  }

  /**
   * @brief Reshape container in place
   * @details Updates extents without moving elements. Total element count must
   * remain unchanged.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_extents Target shape extents
   */
  void reshape(const extents_type &new_extents) {
    if (checked_extents_size(new_extents) != size()) {
      throw std::invalid_argument(
          "flat_vector::reshape: element count must remain unchanged");
    }
    view = view_type(begin_ptr, new_extents);
  }

  /**
   * @brief Reshape container using variadic extents
   * @details Updates extents without moving elements. Total element count must
   * remain unchanged.
   *
   * @par Returns
   *  Nothing.
   * @param [in] new_extents Target extent along each dimension
   */
  template <std::integral... idx_list>
    requires(sizeof...(idx_list) == dimension)
  void reshape(idx_list... new_extents) {
    if (((std::is_signed_v<idx_list> && new_extents < 0) || ...)) {
      throw std::invalid_argument(
          "flat_vector::reshape: extent cannot be negative");
    }
    reshape(extents_type{static_cast<size_type>(new_extents)...});
  }

  /**
   * @brief Construct element at end
   * @details Appends a new element constructed in place. Available only when
   * dimension is 1.
   *
   * @return Reference to the inserted element
   * @param [in] args Arguments forwarded to T's constructor
   */
  template <typename... Args>
    requires(dimension == 1)
  reference emplace_back(Args &&...args) {
    if (end_ptr != capacity_ptr) {
      alloc_traits::construct(alloc, end_ptr, std::forward<Args>(args)...);
      ++end_ptr;
      view = view_type(begin_ptr, extents_type{size()});
      return back();
    }

    const size_type old_size = size();
    if (old_size == max_size()) {
      throw std::length_error("flat_vector::emplace_back exceeds max_size");
    }
    const size_type new_size = old_size + 1;
    const size_type new_cap = next_capacity(new_size);
    flat_vector tmp(uninitialized_tag{}, new_cap, extents_type{new_size},
                    alloc);

    // Construct new element first so args aliasing *this remain valid
    pointer new_slot = tmp.begin_ptr + old_size;
    alloc_traits::construct(tmp.alloc, new_slot, std::forward<Args>(args)...);
    try {
      for (pointer src = begin_ptr; src != end_ptr; ++src) {
        alloc_traits::construct(tmp.alloc, tmp.end_ptr,
                                std::move_if_noexcept(*src));
        ++tmp.end_ptr;
      }
    } catch (...) {
      alloc_traits::destroy(tmp.alloc, new_slot);
      throw;
    }
    ++tmp.end_ptr;

    reset();
    steal(tmp);
    return back();
  }

  /**
   * @brief Append copy of element
   * @details Appends a copy of value to the end. Available only when dimension
   * is 1.
   *
   * @par Returns
   *  Nothing.
   * @param [in] value Value to copy
   */
  void push_back(const T &value)
    requires(dimension == 1)
  {
    emplace_back(value);
  }

  /**
   * @brief Append moved element
   * @details Moves value to the end. Available only when dimension is 1.
   *
   * @par Returns
   *  Nothing.
   * @param [in] value Value to move
   */
  void push_back(T &&value)
    requires(dimension == 1)
  {
    emplace_back(std::move(value));
  }

  /**
   * @brief Remove last element
   * @details Destroys the last element and reduces size by one. Available only
   * when dimension is 1.
   *
   * @par Returns
   *  Nothing.
   */
  void pop_back() noexcept
    requires(dimension == 1)
  {
    --end_ptr;
    alloc_traits::destroy(alloc, end_ptr);
    view = view_type(begin_ptr, extents_type{size()});
  }

  /**
   * @brief Swap contents
   * @details Exchanges buffers, extents, and allocators (if propagated) with
   * other.
   *
   * @par Returns
   *  Nothing.
   * @param [in] other Container to swap with
   */
  void swap(flat_vector &other) noexcept(
      alloc_traits::propagate_on_container_swap::value ||
      alloc_traits::is_always_equal::value) {
    using std::swap;
    if constexpr (alloc_traits::propagate_on_container_swap::value) {
      swap(alloc, other.alloc);
    }
    swap(begin_ptr, other.begin_ptr);
    swap(end_ptr, other.end_ptr);
    swap(capacity_ptr, other.capacity_ptr);
    swap(view, other.view);
  }

  /**
   * @brief Overloaded swap
   * @details Swaps the contents of two flat_vector instances.
   *
   * @par Returns
   *  Nothing.
   * @param [in] lhs First container
   * @param [in] rhs Second container
   */
  friend void swap(flat_vector &lhs,
                   flat_vector &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
  }

  /**
   * @brief Overloaded operator==
   * @details Checks if both containers have equal extents and equal elements.
   * Implicitly defines operator!= as well.
   */
  friend bool operator==(const flat_vector &lhs, const flat_vector &rhs) {
    return lhs.view.extents() == rhs.view.extents() &&
           std::equal(lhs.begin_ptr, lhs.end_ptr, rhs.begin_ptr);
  }

private:
  template <typename... Args>
  static constexpr bool is_no_fill_v =
      (sizeof...(Args) == 1) &&
      (std::is_same_v<std::remove_cvref_t<Args>, no_fill_tag> && ...);

  flat_vector(uninitialized_tag, size_type cap, const extents_type &ext,
              const allocator &a)
      : alloc(a), begin_ptr(allocate_buffer(cap)), end_ptr(begin_ptr),
        capacity_ptr(begin_ptr + cap), view(begin_ptr, ext) {}

  template <std::integral Idx>
  static constexpr size_type to_checked_extent(Idx value) {
    if constexpr (std::is_signed_v<Idx>) {
      if (value < 0) {
        throw std::length_error("flat_vector extent cannot be negative");
      }
    }
    return static_cast<size_type>(value);
  }

  template <std::integral... Idx>
  static constexpr extents_type make_checked_extents(Idx... extents) {
    return extents_type{to_checked_extent(extents)...};
  }

  [[nodiscard]] pointer allocate_buffer(size_type count) {
    if (count == 0) {
      return nullptr;
    }
    return alloc_traits::allocate(alloc, count);
  }

  void deallocate_buffer(pointer ptr, size_type count) noexcept {
    if (ptr != nullptr && count > 0) {
      alloc_traits::deallocate(alloc, ptr, count);
    }
  }

  template <typename... Args>
  void append_constructed(size_type count, const Args &...args) {
    if constexpr (!is_no_fill_v<Args...>) {
      for (size_type i = 0; i < count; ++i) {
        alloc_traits::construct(alloc, end_ptr, args...);
        ++end_ptr;
      }
    }
  }

  void destroy_range(pointer first, pointer last) noexcept {
    while (last != first) {
      --last;
      alloc_traits::destroy(alloc, last);
    }
  }

  void reset() noexcept {
    destroy_range(begin_ptr, end_ptr);
    deallocate_buffer(begin_ptr, capacity());
    begin_ptr = nullptr;
    end_ptr = nullptr;
    capacity_ptr = nullptr;
    view = view_type{};
  }

  void steal(flat_vector &other) noexcept {
    begin_ptr = std::exchange(other.begin_ptr, nullptr);
    end_ptr = std::exchange(other.end_ptr, nullptr);
    capacity_ptr = std::exchange(other.capacity_ptr, nullptr);
    view = std::exchange(other.view, view_type{});
  }

  static constexpr bool has_zero_extent(const extents_type &ext) noexcept {
    for (size_type d = 0; d < dimension; ++d) {
      if (ext.extent(d) == 0) {
        return true;
      }
    }
    return false;
  }

  static constexpr bool needs_fill(const extents_type &old_ext,
                                   const extents_type &new_ext) noexcept {
    if (has_zero_extent(new_ext)) {
      return false;
    }
    if (has_zero_extent(old_ext)) {
      return true;
    }
    for (size_type d = 0; d < dimension; ++d) {
      if (new_ext.extent(d) > old_ext.extent(d)) {
        return true;
      }
    }
    return false;
  }

  size_type checked_extents_size(const extents_type &ext) const {
    if (has_zero_extent(ext)) {
      return 0;
    }
    size_type total = 1;
    const size_type limit = max_size();
    for (size_type d = 0; d < dimension; ++d) {
      const size_type e = ext.extent(d);
      if (total > limit / e) {
        throw std::length_error("flat_vector extents exceed max_size");
      }
      total *= e;
    }
    return total;
  }

  size_type next_capacity(size_type min_needed) const {
    const size_type limit = max_size();
    if (min_needed > limit) {
      throw std::length_error("flat_vector capacity exceeds max_size");
    }
    const size_type cur = capacity();
    if (cur >= limit / 2) {
      return limit;
    }
    return std::max(min_needed, std::max<size_type>(cur * 2, 1));
  }

  static constexpr bool inner_extents_equal(const extents_type &a,
                                            const extents_type &b) noexcept {
    for (size_type d = 1; d < dimension; ++d) {
      if (a.extent(d) != b.extent(d)) {
        return false;
      }
    }
    return true;
  }

  template <std::integral Idx>
  static constexpr bool index_in_range(Idx idx, size_type limit) noexcept {
    if constexpr (std::is_signed_v<Idx>) {
      if (idx < 0) {
        return false;
      }
    }
    return static_cast<size_type>(idx) < limit;
  }

  template <std::size_t... Is, typename... Idx>
  static constexpr bool in_bounds_impl(const extents_type &ext,
                                       std::index_sequence<Is...>,
                                       Idx... indices) noexcept {
    return (index_in_range(indices, ext.extent(Is)) && ...);
  }

  template <typename... Idx>
  static constexpr bool in_bounds(const extents_type &ext,
                                  Idx... indices) noexcept {
    return in_bounds_impl(ext, std::make_index_sequence<dimension>{},
                          indices...);
  }

  template <typename... Idx> void check_bounds(Idx... indices) const {
    if (!in_bounds(view.extents(), indices...)) {
      throw std::out_of_range("flat_vector::at: index out of range");
    }
  }

  template <std::size_t dim = 0, typename Fn, typename... Idx>
  static constexpr void for_each_index(const extents_type &ext, Fn &&fn,
                                       Idx... indices) {
    if constexpr (dim == dimension) {
      fn(indices...);
    } else {
      const size_type limit = ext.extent(dim);
      for (size_type i = 0; i < limit; ++i) {
        for_each_index<dim + 1>(ext, fn, indices..., i);
      }
    }
  }

  template <typename... FillArgs>
  void resize_impl(const extents_type &new_extents,
                   const FillArgs &...fill_args) {
    if (new_extents == view.extents()) {
      return;
    }

    const size_type new_size = checked_extents_size(new_extents);
    const size_type old_size = size();

    if (new_size == 0) {
      destroy_range(begin_ptr, end_ptr);
      end_ptr = begin_ptr;
      view = view_type(begin_ptr, new_extents);
      return;
    }

    if ((old_size == 0 || inner_extents_equal(view.extents(), new_extents)) &&
        new_size <= capacity()) {
      if (new_size < old_size) {
        destroy_range(begin_ptr + new_size, end_ptr);
        end_ptr = begin_ptr + new_size;
      } else if (new_size > old_size) {
        try {
          append_constructed(new_size - old_size, fill_args...);
        } catch (...) {
          destroy_range(begin_ptr + old_size, end_ptr);
          end_ptr = begin_ptr + old_size;
          throw;
        }
      }
      view = view_type(begin_ptr, new_extents);
      return;
    }

    const size_type new_cap =
        new_size > capacity() ? next_capacity(new_size) : capacity();
    reallocate(new_extents, new_size, new_cap, fill_args...);
  }

  void reallocate(size_type new_capacity) {
    if (new_capacity < size()) {
      return;
    }
    if (new_capacity == 0) {
      const extents_type old_extents = view.extents();
      reset();
      view = view_type(nullptr, old_extents);
      return;
    }

    flat_vector tmp(uninitialized_tag{}, new_capacity, view.extents(), alloc);
    for (pointer src = begin_ptr; src != end_ptr; ++src) {
      alloc_traits::construct(tmp.alloc, tmp.end_ptr,
                              std::move_if_noexcept(*src));
      ++tmp.end_ptr;
    }

    reset();
    steal(tmp);
  }

  template <typename... FillArgs>
  void reallocate(const extents_type &new_extents, size_type new_size,
                  size_type new_capacity, const FillArgs &...fill_args) {
    pointer new_buf = allocate_buffer(new_capacity);
    const extents_type old_extents = view.extents();

    // Pass 1: construct all newly added (out-of-bounds) slots first so *this
    // remains untouched if default/copy construction throws.
    if constexpr (!is_no_fill_v<FillArgs...>) {
      size_type fill_progress = 0;
      try {
        for_each_index(new_extents, [&](auto... indices) {
          if (!in_bounds(old_extents, indices...)) {
            alloc_traits::construct(alloc, new_buf + fill_progress,
                                    fill_args...);
          }
          ++fill_progress;
        });
      } catch (...) {
        size_type idx = 0;
        for_each_index(new_extents, [&](auto... indices) {
          if (idx < fill_progress && !in_bounds(old_extents, indices...)) {
            alloc_traits::destroy(alloc, new_buf + idx);
          }
          ++idx;
        });
        deallocate_buffer(new_buf, new_capacity);
        throw;
      }
    }

    // Pass 2: move (if noexcept) or copy existing in-bounds slots.
    size_type move_progress = 0;
    try {
      for_each_index(new_extents, [&](auto... indices) {
        if (in_bounds(old_extents, indices...)) {
          alloc_traits::construct(alloc, new_buf + move_progress,
                                  std::move_if_noexcept(view[indices...]));
        }
        ++move_progress;
      });
    } catch (...) {
      size_type idx = 0;
      for_each_index(new_extents, [&](auto... indices) {
        if ((!is_no_fill_v<FillArgs...> &&
             !in_bounds(old_extents, indices...)) ||
            (idx < move_progress && in_bounds(old_extents, indices...))) {
          alloc_traits::destroy(alloc, new_buf + idx);
        }
        ++idx;
      });
      deallocate_buffer(new_buf, new_capacity);
      throw;
    }

    // Commit: noexcept from here on.
    destroy_range(begin_ptr, end_ptr);
    deallocate_buffer(begin_ptr, capacity());
    begin_ptr = new_buf;
    end_ptr = new_buf + new_size;
    capacity_ptr = new_buf + new_capacity;
    view = view_type(begin_ptr, new_extents);
  }
};

} // namespace core::container
#endif
