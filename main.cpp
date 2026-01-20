#include "Event/event.hpp"
#include <iostream>
#include <vector>

class TestClass {
public:
  TestClass() : value_(1) {}
  TestClass(int value) : value_(value) {}
  TestClass(const TestClass &other) { value_ = other.value_; }
  TestClass(TestClass &&other) { value_ = other.value_; }
  ~TestClass() {}

  void double_value(int value) { value_ = value * 2; }
  void print_value() { std::cout << value_; }
  int value_ = 0;
};

int main(int argc, char **argv) {
  Utilities::Event<int> test_event;
  TestClass test_class(10);
  test_event.AddMethod<TestClass>(&test_class, &TestClass::double_value);
  test_event(3);
  std::cout << test_class.value_ << std::endl;
}