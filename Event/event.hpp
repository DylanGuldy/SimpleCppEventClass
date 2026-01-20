#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace Utilities {

template <typename... Args> class Event final {
private:
  typedef typename std::function<void(Args...)> CallbackFunction;

  struct Callback {
  private:
    void *object_;
    CallbackFunction callback_function_;
    void *callback_address_;

  public:
    bool should_remove_ = false;

  public:
    Callback() {}
    template <typename TObject>
    Callback(TObject *object, void (TObject::*method)(Args...)) noexcept {
      object_ = object;
      memcpy(callback_address_, &method, sizeof(method));
      callback_function_ = [this, object, method](Args... args) {
        if (nullptr == object_) {
          should_remove_ = true;
          return;
        }
        (object->*method)(std::forward<Args>(args)...);
      };
    }

    Callback(CallbackFunction callback) {
      object_ = nullptr;
      callback_address_ = nullptr;
      callback_function_ = callback;
    }
    Callback(const Callback &other) noexcept {
      object_ = other.object_;
      callback_address_ = other.callback_address_;
      callback_function_ = other.callback_function_;
    }
    Callback(CallbackFunction &&other) noexcept {
      object_ = other.object_;
      callback_address_ = std::move(other.callback_address_);
      callback_function_ = std::move(other.callback_);
      other.object_ = nullptr;
      callback_function_ = nullptr;
    }
    ~Callback() {}

    CallbackFunction &operator=(const CallbackFunction &other) {
      object_ = other.object_;
      callback_function_ = other.callback_function_;
      callback_address_ = other.callback_address_;
      return *this;
    }

    bool operator==(const Callback &other) const {
      bool functions_are_same = (callback_address_ == other.callback_address_);
      return AreObjectsSame(other) && functions_are_same;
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
  Event() {}
  ~Event() {}

  Event &operator+=(const CallbackFunction &callback) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    callback_list_.emplace_back(Callback(callback));
    return *this;
  }

  Event &operator-=(const CallbackFunction &callback) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    for (auto &registered_callback : callback_list_) {
      if (registered_callback == Callback(callback)) {
        registered_callback.should_remove_ = true;
        cleanup_list_.emplace_back(registered_callback);
        break;
      }
    }
    return *this;
  }

  void operator()(Args... args) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    for (auto &item : cleanup_list_) {
      auto it = std::find(callback_list_.begin(), callback_list_.end(), item);
      if (it != callback_list_.end()) {
        callback_list_.erase(it);
      }
    }
    cleanup_list_.clear();
    for (auto &callback : callback_list_) {
      if (callback.should_remove_) {
        callback_list_.erase(
            std::remove(callback_list_.begin(), callback_list_.end(), callback),
            callback_list_.end());
        continue;
      }
      callback(std::forward<Args>(args)...);
    }
  }

  template <typename TObject>
  void AddMethod(TObject *object, void (TObject::*method)(Args...)) {
    std::lock_guard<std::mutex> lock(vector_mutex_);
    callback_list_.emplace_back(Callback(object, method));
  }

  template <typename TObject>
  void RemoveMethod(TObject *object, void (TObject::*method)(Args...)) {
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