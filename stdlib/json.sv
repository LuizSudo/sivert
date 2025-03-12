// Sivert Standard Library - JSON Module
import core::*
import collections::*

enum JsonValue {
    Null,
    Bool(bool),
    Number(float),
    String(string),
    Array(Vec<JsonValue>),
    Object(HashMap<string, JsonValue>)
}

impl JsonValue {
    function parse(s: string) -> Result<JsonValue, string> {
        @intrinsic("json_parse")
    }
    
    function stringify(&self) -> string {
        match self {
            JsonValue::Null => "null",
            JsonValue::Bool(b) => if b { "true" } else { "false" },
            JsonValue::Number(n) => n.to_string(),
            JsonValue::String(s) => "\"" + s + "\"",
            JsonValue::Array(arr) => {
                let items = arr.iter().map(|v| v.stringify()).collect()
                "[" + items.join(",") + "]"
            },
            JsonValue::Object(obj) => {
                let pairs = obj.iter().map(|(k, v)| {
                    "\"" + k + "\":" + v.stringify()
                }).collect()
                "{" + pairs.join(",") + "}"
            }
        }
    }
    
    function get(&self, key: string) -> Option<&JsonValue> {
        match self {
            JsonValue::Object(obj) => obj.get(&key),
            _ => None
        }
    }
    
    function as_bool(&self) -> Option<bool> {
        match self {
            JsonValue::Bool(b) => Some(*b),
            _ => None
        }
    }
    
    function as_number(&self) -> Option<float> {
        match self {
            JsonValue::Number(n) => Some(*n),
            _ => None
        }
    }
    
    function as_string(&self) -> Option<&string> {
        match self {
            JsonValue::String(s) => Some(s),
            _ => None
        }
    }
}

export *
