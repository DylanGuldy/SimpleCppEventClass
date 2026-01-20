#include "Event/event.hpp"
#include <iostream>
#include <vector>

class TestClass {
public:
  TestClass() : value_(1) {}
  TestClass(int *value) : ptr(value) {}
  TestClass(int value) : value_(value) {}
  TestClass(const TestClass &other) { value_ = other.value_; }
  TestClass(TestClass &&other) { value_ = other.value_; }
  ~TestClass() {}

  void double_value(int value) { value_ = value * 2; }
  void multiply_ptr_value(int multiplier) {
    if (ptr) {
      *ptr = (*ptr) * multiplier;
    }
  }
  void print_value() { std::cout << value_; }
  int value_ = 0;
  int *ptr;
};

void TestAutoObjRemoval(Utilities::Event<int> &event, int *ptr) {
  TestClass test_class(ptr);
  event.AddMethod(&test_class, &TestClass::multiply_ptr_value);
}

void TestSimpleFunction(int value) {
  std::cout << "Simple function called with value: " << value << std::endl;
}

int main(int argc, char **argv) {
  Utilities::Event<int> test_event;
  int test_value = 10;

  // This guy shouldn't run
  TestAutoObjRemoval(test_event, &test_value);
  // This guy should run
  test_event += TestSimpleFunction;

  // This guy should run too
  TestClass test_class(11);
  test_event.AddMethod(&test_class, &TestClass::double_value);

  test_event(6);

  std::cout << "Pointer: " << test_value
            << " Should me the original 10, as it never got multiplied"
            << std::endl;

  std::cout << "TestClass value: " << test_class.value_
            << " Should have been modified." << std::endl;
  return 0;
}