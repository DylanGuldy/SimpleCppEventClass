#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Utilities {

/**
 * @brief An event class that registers simple function call backs and method
 * call backs. Callbacks must return void and have the same args as the
 * templated event calss. e.g. Event<int, float> means registered calbacks must
 * be void function(int, float)
 *
 * @tparam Args
 */
template <typename... Args> class Event final {
private:
  typedef typename std::function<void(Args...)> CallbackFunction;

  struct Callback {
  private:
    void *object_;
    CallbackFunction callback_function_;
    std::unique_ptr<uint8_t[]> callback_address_;
    size_t callback_size_;

  public:
    bool should_remove_ = false;

  public:
    Callback() {}

    /**
     * @brief Construct a Callback for a method using the object to call and the
     * method
     *
     * @tparam TObject
     * @param object Pointer to object
     * @param method Method pointer, should return a void and have inputs that
     * match Args...
     */
    template <typename TObject>
    Callback(TObject *object, void (TObject::*method)(Args...)) {
      if (nullptr == object) {
        throw std::invalid_argument("object pointer is null");
      }
      if (nullptr == method) {
        throw std::invalid_argument("method pointer is null");
      }
      object_ = object;
      static_assert(sizeof(method) <= 32, "Member pointer too large");
      callback_size_ = sizeof(method);
      callback_address_ = std::make_unique<uint8_t[]>(callback_size_);
      memcpy(callback_address_.get(), &method, sizeof(method));

      callback_function_ = [this, object, method](Args... args) {
        if (nullptr == object_) {
          should_remove_ = true;
          return;
        }
        (object->*method)(std::forward<Args>(args)...);
      };
    }

    /**
     * @brief Construct a new Callback object for a simple function
     *
     * @param callback function pointer for void function(Args)
     */
    Callback(CallbackFunction callback) {
      object_ = nullptr;
      static_assert(sizeof(callback) <= 32, "Member pointer too large");
      callback_size_ = sizeof(callback);
      callback_address_ = std::make_unique<uint8_t[]>(callback_size_);
      memcpy(callback_address_.get(), &callback, sizeof(callback));
      callback_function_ = callback;
    }

    /**
     * @brief Copy constructor
     *
     * @param other other object
     */
    Callback(const Callback &other) noexcept {
      object_ = other.object_;
      callback_size_ = other.callback_size_;
      callback_address_ = std::make_unique<uint8_t[]>(callback_size_);
      memcpy(callback_address_.get(), other.callback_address_.get(),
             callback_size_);
      callback_function_ = other.callback_function_;
    }

    /**
     * @brief Move constructor
     *
     * @param other
     */
    Callback(Callback &&other) noexcept {
      object_ = other.object_;
      callback_address_ = std::move(other.callback_address_);
      callback_function_ = std::move(other.callback_function_);
      callback_size_ = other.callback_size_;
      should_remove_ = other.should_remove_;
      other.object_ = nullptr;
      other.callback_address_ = nullptr;
      other.callback_function_ = nullptr;
      other.callback_size_ = 0;
      other.should_remove_ = false;
    }

    ~Callback() {}

    /**
     * @brief = operator
     *
     * @param other
     * @return Callback&
     */
    Callback &operator=(const Callback &other) {
      if (this != &other) {
        object_ = other.object_;
        callback_size_ = other.callback_size_;
        callback_address_ = std::make_unique<uint8_t[]>(callback_size_);
        memcpy(callback_address_.get(), other.callback_address_.get(),
               callback_size_);
        callback_function_ = other.callback_function_;
      }
      return *this;
    }

    /**
     * @brief = operator for simple function
     *
     * @param other
     * @return Callback&
     */
    Callback &operator=(const CallbackFunction &other) {
      object_ = nullptr;
      callback_address_ = nullptr;
      callback_size_ = 0;
      callback_function_ = other;
      return *this;
    }

    /**
     * @brief Comparison with another Callback
     *
     * @param other
     * @return true
     * @return false
     */
    bool operator==(const Callback &other) const {
      // I don't love this, the idea is to handle null function pointers,
      // meaning lambdas. But this isn't equpt for lamdas.
      if (callback_address_ == nullptr || other.callback_address_ == nullptr) {
        return callback_address_ == other.callback_address_ &&
               AreObjectsSame(other) && callback_size_ == other.callback_size_;
      }

      bool functions_are_same =
          (memcmp(callback_address_.get(), other.callback_address_.get(),
                  callback_size_) == 0);
      bool function_sizes_are_same = (callback_size_ == other.callback_size_);
      return AreObjectsSame(other) && functions_are_same &&
             function_sizes_are_same;
    }

    void operator()(Args... args) {
      if (should_remove_) {
        return;
      }
      return callback_function_(std::forward<Args>(args)...);
    }

    bool AreObjectsSame(const Callback &other) const {
      return (object_ == other.object_);
    }
  };

public:
  /**
   * @brief Empty constructor
   *
   */
  Event() {}
  ~Event() {}

  /**
   * @brief += operator to add a simple function callback
   *
   * @param callback
   * @return Event&
   */
  Event &operator+=(const CallbackFunction &callback) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    callback_list_.emplace_back(Callback(callback));
    return *this;
  }

  /**
   * @brief -= operator to remove a simple function callback
   *
   * @param callback
   * @return Event&
   */
  Event &operator-=(const CallbackFunction &callback) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    Callback callback_to_delete(callback);
    for (auto &registered_callback : callback_list_) {
      if (registered_callback == callback_to_delete) {
        registered_callback.should_remove_ = true;
        cleanup_list_.emplace_back(registered_callback);
        break;
      }
    }
    return *this;
  }

  /**
   * @brief Call all registered callbacks with the provided args. This also
   * cleans out all callbacks to be removed before execution
   *
   * @param args
   */
  void operator()(Args... args) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    // @todo: find a way to combine the next two steps
    // First clean up any manually marked items for removal
    for (auto &item : cleanup_list_) {
      auto it = std::find(callback_list_.begin(), callback_list_.end(), item);
      if (it != callback_list_.end()) {
        callback_list_.erase(it);
      }
    }
    cleanup_list_.clear();

    // Erase marked items, these are ones that were marked for removal during
    // execution
    callback_list_.erase(
        std::remove_if(callback_list_.begin(), callback_list_.end(),
                       [](const Callback &cb) { return cb.should_remove_; }),
        callback_list_.end());

    // Finally, call all the remaining callbacks
    for (auto &callback : callback_list_) {
      callback(std::forward<Args>(args)...);
    }
  }

  /**
   * @brief Add a method callback
   *
   * @tparam TObject
   * @param object Pointer to object
   * @param method Method pointer, should return a void and have inputs that
   * match Args...
   */
  template <typename TObject>
  void AddMethod(TObject *object, void (TObject::*method)(Args...)) {
    if (nullptr == object) {
      throw std::invalid_argument("object pointer is null");
    }
    if (nullptr == method) {
      throw std::invalid_argument("method pointer is null");
    }
    std::lock_guard<std::mutex> lock(vector_mutex_);
    callback_list_.emplace_back(Callback(object, method));
  }

  /**
   * @brief Remove a method callback
   *
   * @tparam TObject
   * @param object Pointer to object
   * @param method Method pointer, should return a void and have inputs that
   * match Args...
   */
  template <typename TObject>
  void RemoveMethod(TObject *object, void (TObject::*method)(Args...)) {
    if (nullptr == object) {
      throw std::invalid_argument("object pointer is null");
    }
    if (nullptr == method) {
      throw std::invalid_argument("method pointer is null");
    }
    std::lock_guard<std::mutex> lock(vector_mutex_);
    Callback target_callback(object, method);
    for (auto &registered_callback : callback_list_) {
      if (registered_callback == target_callback) {
        registered_callback.should_remove_ = true;
        cleanup_list_.emplace_back(registered_callback);
        break;
      }
    }
  }

private:
  std::vector<Callback> callback_list_;
  std::vector<Callback> cleanup_list_;
  std::mutex vector_mutex_;
};

} // namespace Utilities