#include "prelude.h"
#include <cmath>

SCENARIO( "Conversion between numbers and doubles", "[model][number]" ) {
  GIVEN( "Doubles which are no multiples of the precision of numbers" ) {
    const double precision = BPMNOS_NUMBER_PRECISION;
    THEN( "A double is converted to the nearest number" ) {
      REQUIRE( number(1.4 * precision) == number(precision) );
      REQUIRE( number(1.6 * precision) == number(2 * precision) );
      REQUIRE( number(0.4 * precision) == number(0) );
      REQUIRE( to_value(1.6 * precision).value() == number(2 * precision) );
      REQUIRE( cast(1.6 * precision, ValueType::DECIMAL) == number(2 * precision) );
    }
    THEN( "The sign of a double does not change the magnitude of the number" ) {
      REQUIRE( number(-1.4 * precision) == number(-precision) );
      REQUIRE( number(-1.6 * precision) == number(-2 * precision) );
      REQUIRE( number(-0.4 * precision) == number(0) );
    }
  }

  GIVEN( "Numbers obtained from square roots" ) {
    THEN( "A number is unchanged when it is converted to a double and back" ) {
      size_t changed = 0;
      for ( int i = 0; i < 10000; i++ ) {
        const number value = std::sqrt((double)i);
        if ( number((double)value) != value || number(-(double)value) != number(-std::sqrt((double)i)) ) {
          changed++;
        }
      }
      REQUIRE( changed == 0 );
    }
    THEN( "Adding zero to a number in double precision does not change it" ) {
      // the distance between (0,0) and (4,13), which truncation decreases by the precision
      const number distance = std::sqrt(185.0);
      REQUIRE( to_value((double)distance + 0.0).value() == distance );
    }
  }

  GIVEN( "Decimals written with two digits" ) {
    THEN( "A decimal has the same number as the quotient of the integers it stands for" ) {
      size_t different = 0;
      for ( int i = 0; i < 10000; i++ ) {
        const std::string text = std::to_string(i / 100) + "." + std::to_string(i % 100 / 10) + std::to_string(i % 10);
        // a hundred times the number is the integer exactly if the number is the decimal
        number sum = 0;
        const number value = to_number(text, ValueType::DECIMAL);
        for ( int j = 0; j < 100; j++ ) {
          sum += value;
        }
        if ( sum != number((long)i) ) {
          different++;
        }
      }
      REQUIRE( different == 0 );
    }
  }
}

SCENARIO( "Precision of numbers", "[model][number]" ) {
  GIVEN( "Numbers used as bounds" ) {
    THEN( "Adding or subtracting the precision always gives the next number" ) {
      size_t unchanged = 0;
      size_t skipped = 0;
      for ( int i = -10000; i < 10000; i++ ) {
        const number bound = i * BPMNOS_NUMBER_PRECISION;
        number next = bound;
        next += BPMNOS_NUMBER_PRECISION;
        if ( !(next > bound) ) {
          unchanged++;
        }
        if ( next != number((i + 1) * BPMNOS_NUMBER_PRECISION) ) {
          skipped++;
        }
        next -= BPMNOS_NUMBER_PRECISION;
        if ( next != bound ) {
          skipped++;
        }
      }
      REQUIRE( unchanged == 0 );
      REQUIRE( skipped == 0 );
    }
  }
}

SCENARIO( "Conversion of numbers to integers", "[model][number]" ) {
  GIVEN( "Numbers with a fraction" ) {
    THEN( "The fraction is dropped" ) {
      REQUIRE( (int)number(2.7) == 2 );
      REQUIRE( (int)number(-2.7) == -2 );
      REQUIRE( (long)number(0.999) == 0 );
      REQUIRE( (size_t)number(2.7) == 2 );
      REQUIRE( cast(2.7, ValueType::INTEGER) == number(2) );
      REQUIRE( cast(-2.7, ValueType::INTEGER) == number(-2) );
    }
  }
  GIVEN( "Numbers without a fraction" ) {
    THEN( "The integer is obtained exactly" ) {
      REQUIRE( (long)number(1000000000L) == 1000000000L );
      REQUIRE( (long)number(-1000000000L) == -1000000000L );
      REQUIRE( (size_t)number(123456789L) == 123456789 );
    }
  }
}
