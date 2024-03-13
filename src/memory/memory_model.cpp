#include "memory_model.hpp"
#include <algorithm>

namespace sivert::memory {

// Helper function to determine if a type is Copy
bool is_type_copy(const semantic::types::Type& type) {
    using namespace semantic::types;
    
    // Primitive types are Copy
    if (type.kind == TypeKind::PRIMITIVE) {
        return true;
    }
    
    // Optional types are Copy if their base is Copy
    if (type.kind == TypeKind::OPTIONAL) {
        auto& opt = static_cast<const OptionalType&>(type);
        return is_type_copy(*opt.base_type);
    }
    
    // Tuple types are Copy if all elements are Copy
    if (type.kind == TypeKind::TUPLE) {
        auto& tuple = static_cast<const TupleType&>(type);
        return std::all_of(tuple.elements.begin(), tuple.elements.end(),
                          [](const auto& elem) { return is_type_copy(*elem); });
    }
    
    // Arrays, functions, classes are not Copy by default
    return false;
}

// Helper function to determine if a type needs Drop
bool is_type_drop(const semantic::types::Type& type) {
    using namespace semantic::types;
    
    // Primitive types don't need Drop
    if (type.kind == TypeKind::PRIMITIVE) {
        return false;
    }
    
    // Arrays, classes, and complex types need Drop
    if (type.kind == TypeKind::ARRAY || 
        type.kind == TypeKind::CLASS || 
        type.kind == TypeKind::FUNCTION) {
        return true;
    }
    
    // Optional types need Drop if their base needs Drop
    if (type.kind == TypeKind::OPTIONAL) {
        auto& opt = static_cast<const OptionalType&>(type);
        return is_type_drop(*opt.base_type);
    }
    
    // Tuple types need Drop if any element needs Drop
    if (type.kind == TypeKind::TUPLE) {
        auto& tuple = static_cast<const TupleType&>(type);
        return std::any_of(tuple.elements.begin(), tuple.elements.end(),
                          [](const auto& elem) { return is_type_drop(*elem); });
    }
    
    return false;
}

}  // namespace sivert::memory
