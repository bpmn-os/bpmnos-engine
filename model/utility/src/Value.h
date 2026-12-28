#ifndef BPMNOS_Model_Value_H
#define BPMNOS_Model_Value_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "Number.h"

namespace BPMNOS {

enum ValueType { BOOLEAN, INTEGER, DECIMAL, STRING };

typedef std::optional<number> Value;

/**
 * @brief A list of values that is neither status nor data, such as the header of a message.
 */
typedef std::vector<Value> Values;

/**
 * @brief An object, i.e. a structured value with arrays, held by a status or data and shared copy-on-write.
 */
struct Object;

/**
 * @brief The status of a token: its attribute values, indexed by `attribute->index`, and its objects, indexed
 * in their own numbering.
 */
struct Status {
  Status() = default;
  explicit Status(size_t size) : attributes(size) {}
  std::vector<Value> attributes;
  std::vector< std::shared_ptr<const Object> > objects;
};

struct SharedData;

/**
 * @brief Data: the attribute values, indexed by `attribute->index`, and the objects, indexed in their own
 * numbering, held by a state machine or copied from a data chain.
 */
struct Data {
  Data() = default;
  explicit Data(size_t size) : attributes(size) {}
  /// @brief Copies the values and objects a data chain refers to.
  Data(const SharedData& data);
  std::vector<Value> attributes;
  std::vector< std::shared_ptr<const Object> > objects;
};

/**
 * @brief A data chain: references to the attribute values and objects of the data of a scope and of the scopes
 * enclosing it, the outermost first.
 */
struct SharedData {
  SharedData() = default;
  /// @brief Extends a data chain by the data of a scope.
  SharedData(const SharedData& other, Data& data);
  /// @brief Begins a data chain with the data of a scope.
  SharedData(Data& data);
  /// @brief Appends the attribute values and objects of the data of a scope.
  void add(Data& data);
  std::vector< std::reference_wrapper<Value> > attributes;
  std::vector< std::reference_wrapper< std::shared_ptr<const Object> > > objects;
};


/**
 * @brief Converts a string to a number.
 */
number to_number(const std::string& valueString, const ValueType& type);

/**
 * @brief Converts the result of an evaluated expression to a value, keeping an absent result absent.
 *
 * An expression is evaluated at the precision of a double, whereas a value is a number, so a result that
 * becomes a value is converted here, to the nearest number. The conversion loses precision and is therefore asked for rather than
 * done on the way out of the evaluation, so that a caller deriving further values from a result — the
 * discretizer of a choice being the one that does — keeps the precision it was evaluated at.
 */
Value to_value(std::optional<double> result);

/**
 * @brief Casts a number to a single value of the given type as in C++: to an integer by truncation towards zero, to
 * a boolean as 1 for every number but 0, and to a decimal or string by rounding to the nearest number.
 */
number cast(double value, const ValueType& type);

/**
 * @brief Converts a number to the text of a value of the given type, a decimal always being written with a decimal
 * point, `1.0` rather than `1`, so that the text is read back as a value of the same type.
 */
std::string to_string(number numberValue, const ValueType& type);


} // BPMNOS

#endif // BPMNOS_Model_Value_H
