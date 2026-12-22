#pragma once

#include <cstddef>
#include <initializer_list>
#include <new>
#include <type_traits>
#include <utility>

namespace zeroerr {
namespace detail {
// Log literal and test argument lists own their elements. Empty lists do not allocate.
template <class T>
class List {
    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;

    explicit List(std::size_t capacity) : capacity_(capacity) {
        if (!capacity) return;
        if (capacity > std::size_t(-1) / sizeof(T)) throw std::bad_array_new_length();
#if defined(__cpp_aligned_new)
        data_ = static_cast<T*>(::operator new(sizeof(T) * capacity, std::align_val_t(alignof(T))));
#else
        static_assert(alignof(T) <= alignof(std::max_align_t), "Over-aligned elements require C++17");
        data_ = static_cast<T*>(::operator new(sizeof(T) * capacity));
#endif
    }

public:
    using value_type = T;
    List() = default;
    List(std::initializer_list<T> values) : List(values.size()) {
        for (const auto& value : values) push_back(value);
    }
    List(const List& other) : List(other.size()) {
        for (const auto& value : other) push_back(value);
    }
    // Accept existing vectors of decorators and command-line arguments.
    template <class Range, typename std::enable_if<
        std::is_same<typename Range::value_type, T>::value, int>::type = 0>
    List(const Range& values) : List(values.size()) {
        for (const auto& value : values) push_back(value);
    }
    List(List&& other) noexcept { swap(other); }
    List& operator=(List other) noexcept {
        swap(other);
        return *this;
    }
    ~List() {
        clear();
#if defined(__cpp_aligned_new)
        ::operator delete(data_, std::align_val_t(alignof(T)));
#else
        ::operator delete(data_);
#endif
    }
    void swap(List& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(capacity_, other.capacity_);
    }
    void clear() noexcept {
        while (size_) data_[--size_].~T();
    }
    void reserve(std::size_t capacity) {
        if (capacity <= capacity_) return;
        List next(capacity);
        for (auto& value : *this) next.push_back(std::move_if_noexcept(value));
        swap(next);
    }
    template <class... Args>
    T& emplace_back(Args&&... args) {
        if (size_ == capacity_) {
            // Materialize arguments before relocating any referenced elements.
            T value(std::forward<Args>(args)...);
            if (size_ > std::size_t(-1) / 2) throw std::bad_array_new_length();
            reserve(size_ ? size_ * 2 : 1);
            return emplace_back(std::move_if_noexcept(value));
        }
        ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
        return data_[size_++];
    }
    void push_back(const T& value) { emplace_back(value); }
    void push_back(T&& value) { emplace_back(std::move(value)); }
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    const T& back() const { return data_[size_ - 1]; }
    T* begin() noexcept { return data_; }
    const T* begin() const noexcept { return data_; }
    T* end() noexcept { return size_ ? data_ + size_ : data_; }
    const T* end() const noexcept { return size_ ? data_ + size_ : data_; }
    T& operator[](std::size_t i) { return data_[i]; }
    const T& operator[](std::size_t i) const { return data_[i]; }
};

}  // namespace detail
}  // namespace zeroerr
