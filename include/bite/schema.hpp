#ifndef BITE_SCHEMA_HPP
#define BITE_SCHEMA_HPP

namespace bite {

// Specialize for an unqualified user-defined type to register its fields.
template <class T>
struct schema {
  // Reserved marker distinguishing the primary template from even an empty
  // or incomplete specialization.
  using bite_default_schema = void;
};

}  // namespace bite

#endif  // BITE_SCHEMA_HPP
