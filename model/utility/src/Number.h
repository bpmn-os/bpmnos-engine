#ifndef BPMNOS_Number_H
#define BPMNOS_Number_H

#include <cnl/rounding_integer.h>
#include <cnl/scaled_integer.h>
#include <limits>
#include <string>
#include <type_traits>

//#define BPMNOS_NUMBER_TYPE double

//scaled_integer< int32_t, power<-3,10> > has max: 2.1 million, and precision: 0.001
//scaled_integer< int64_t, power<-6,10> > has max: 9.2 trillion, and precision: 0.000001    
         
#define BPMNOS_NUMBER_REP int64_t
#define BPMNOS_NUMBER_SCALE 6
#define BPMNOS_NUMBER_TYPE cnl::scaled_integer< cnl::rounding_integer< BPMNOS_NUMBER_REP, cnl::nearest_rounding_tag >, cnl::power<-BPMNOS_NUMBER_SCALE,10> >
// The precision is the literal 1e-<scale>, the scale being expanded before it is appended
#define BPMNOS_NUMBER_POWER(scale) 1e-##scale
#define BPMNOS_NUMBER_PRECISION_OF(scale) BPMNOS_NUMBER_POWER(scale)
#define BPMNOS_NUMBER_PRECISION BPMNOS_NUMBER_PRECISION_OF(BPMNOS_NUMBER_SCALE)

// Specialize cnl::scale for the conversion of BPMNOS_NUMBER_TYPE to an integer, which cnl does not provide for a
// rounding integer. A floating point value is rounded to the nearest number, whereas a number is converted to an
// integer by truncation towards zero. The conversion is given for every rounding tag, as cnl writes a number to a
// stream with another tag than it is stored with.
namespace cnl {
  template <class RoundingTag>
  struct scale<-BPMNOS_NUMBER_SCALE, 10, rounding_integer< BPMNOS_NUMBER_REP, RoundingTag >> {
    constexpr BPMNOS_NUMBER_REP operator()(const rounding_integer< BPMNOS_NUMBER_REP, RoundingTag >& value) const {
      BPMNOS_NUMBER_REP divisor = 1;
      for ( int i = 0; i < BPMNOS_NUMBER_SCALE; i++ ) {
        divisor *= 10;
      }
      return unwrap(value) / divisor;
    }
  };
}

// Specialize cnl::convert_operator for the rounding of a double to the nearest integer, which cnl computes in the
// slower long double. A half is rounded away from zero. The largest double below 0.5 is added instead of 0.5, as the
// sum with 0.5 may itself be rounded up to the next integer.
namespace cnl {
  template <>
  struct convert_operator< nearest_rounding_tag, _impl::native_tag, BPMNOS_NUMBER_REP, double > {
    constexpr BPMNOS_NUMBER_REP operator()(const double& value) const {
      constexpr double half = 0.49999999999999994;
      return static_cast<BPMNOS_NUMBER_REP>( value + ( value >= 0 ? half : -half ) );
    }
  };
}

// Specialize std::hash for BPMNOS_NUMBER_TYPE
namespace std {
  template <>
  struct hash<BPMNOS_NUMBER_TYPE> {
    std::size_t operator()(const BPMNOS_NUMBER_TYPE& value) const {
      // Hash the underlying value
      return std::hash<BPMNOS_NUMBER_REP>()(cnl::unwrap(value));
    }
  };

  template <>
  struct hash<const BPMNOS_NUMBER_TYPE> {
    std::size_t operator()(const BPMNOS_NUMBER_TYPE& value) const {
      // Hash the underlying value
      return std::hash<BPMNOS_NUMBER_REP>()(cnl::unwrap(value));
    }
  };
}

// Ensure that a number multiplied by a double computes as floating point (fixed-point numbers could overflow) 
static_assert(
  std::is_floating_point_v<decltype(BPMNOS_NUMBER_TYPE{} * double{})>,
  "a number multiplied by a double must be computed in floating point"
);
static_assert(
  std::is_floating_point_v<decltype(double{} * BPMNOS_NUMBER_TYPE{})>,
  "a double multiplied by a number must be computed in floating point"
);


namespace BPMNOS {

  typedef BPMNOS_NUMBER_TYPE number;

  double stod(const std::string& str);
  int stoi(const std::string& str);

  /**
   * @brief Converts a double to a string without trailing zeros after the decimal point.
   */
  std::string to_string(double value);

} // namespace BPMNOS

#endif // BPMNOS_Number_H

