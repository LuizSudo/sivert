#include "lsp_server.hpp"
#include "refactoring_provider.hpp"
#include <iostream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>

using json = nlohmann::json;

namespace sivert::lsp {

// Forward declarations for helper functions
namespace {
std::string refactoring_kind_to_string(RefactoringKind kind);
json workspace_edit_to_json(const WorkspaceEdit& edit);
}

namespace {

size_t position_to_offset(const std::string& content, Position position) {
  size_t offset = 0;
  int line = 0;
  int character = 0;

  for (char c : content) {
    if (line == position.line && character == position.character) {
      break;
    }

    ++offset;
    if (c == '\n') {
      ++line;
      character = 0;
    } else {
      ++character;
    }
  }

  return offset;
}

Position offset_to_position(const std::string& content, size_t offset) {
  int line = 0;
  int character = 0;
  size_t index = 0;

  while (index < content.size() && index < offset) {
    char c = content[index++];
    if (c == '\n') {
      ++line;
      character = 0;
    } else {
      ++character;
    }
  }

  return Position{line, character};
}

bool is_word_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

std::string extract_word_at_position(const std::string& content,
                                     size_t offset) {
  if (content.empty() || offset >= content.size()) {
    return {};
  }

  size_t pos = offset;
  if (!is_word_char(content[pos]) && pos > 0) {
    --pos;
  }

  size_t start = pos;
  while (start > 0 && is_word_char(content[start - 1])) {
    --start;
  }

  size_t end = pos;
  while (end < content.size() && is_word_char(content[end])) {
    ++end;
  }

  if (end <= start) {
    return {};
  }

  return content.substr(start, end - start);
}

Range calculate_word_range(const std::string& content, size_t offset) {
  if (content.empty()) {
    return Range{{0, 0}, {0, 0}};
  }

  size_t pos = offset;
  if (pos >= content.size() && !content.empty()) {
    pos = content.size() - 1;
  }

  size_t start = pos;
  while (start > 0 && is_word_char(content[start - 1])) {
    --start;
  }

  size_t end = pos;
  while (end < content.size() && is_word_char(content[end])) {
    ++end;
  }

  Position start_pos = offset_to_position(content, start);
  Position end_pos = offset_to_position(content, end);
  return Range{start_pos, end_pos};
}

// Infer the type at a given position by parsing and analyzing the document
std::string infer_type_at_position(const std::string& content, size_t offset) {
  try {
    // Parse the document
    sivert::Lexer lexer(content);
    auto tokens = lexer.tokenize();
    
    sivert::Parser parser(tokens);
    auto ast = parser.parse();
    
    // Find the token at the given offset
    std::string symbol_name = extract_word_at_position(content, offset);
    if (symbol_name.empty()) {
      return {};
    }
    
    // Look up the symbol in the AST to find its type
    // This uses a simplified approach - a full implementation would
    // traverse the AST and use the semantic analyzer's type inference
    
    // Try to find variable declaration for this symbol
    for (const auto& decl : ast->declarations) {
      if (decl->get_node_type() == ast::NodeType::VARIABLE_DECL) {
        auto var_decl = std::static_pointer_cast<ast::VariableDecl>(decl);
        if (var_decl->name == symbol_name && var_decl->type) {
          return var_decl->type->to_string();
        }
      }
    }
    
    // Check if it's a function call by looking for patterns
    // Simple heuristic: if followed by '(', it's likely a function
    if (offset < content.size()) {
      size_t pos = offset;
      while (pos < content.size() && std::isspace(content[pos])) {
        ++pos;
      }
      if (pos < content.size() && content[pos] == '(') {
        // It's a function call - try to find the function return type
        for (const auto& decl : ast->declarations) {
          if (decl->get_node_type() == ast::NodeType::FUNCTION_DECL) {
            auto func_decl = std::static_pointer_cast<ast::FunctionDecl>(decl);
            if (func_decl->name == symbol_name && func_decl->return_type) {
              return func_decl->return_type->to_string();
            }
          }
        }
      }
    }
    
    // Check for method/property access (e.g., obj.field or obj.method())
    // Look backward for '.' or '::' to find the parent object
    if (offset > 0) {
      size_t back_pos = offset - 1;
      // Skip whitespace backward
      while (back_pos > 0 && std::isspace(content[back_pos])) {
        --back_pos;
      }
      
      // Check for member access operators
      if (back_pos > 0 && content[back_pos] == '.') {
        // Property/method access - find parent object
        size_t obj_end = back_pos;
        while (obj_end > 0 && std::isspace(content[obj_end - 1])) {
          --obj_end;
        }
        
        // Extract parent object name
        size_t obj_start = obj_end;
        while (obj_start > 0 && is_word_char(content[obj_start - 1])) {
          --obj_start;
        }
        
        if (obj_start < obj_end) {
          std::string parent_obj = content.substr(obj_start, obj_end - obj_start);
          
          // Recursively infer parent type
          std::string parent_type = infer_type_at_position(content, obj_start);
          if (!parent_type.empty()) {
            // Try to find the field/method type in the parent class
            // This would require looking up the class definition
            // For now, return a placeholder indicating member access
            return parent_type + "." + symbol_name;
          }
        }
      }
      
      // Check for static/module access (e.g., Module::function)
      if (back_pos > 1 && content[back_pos] == ':' && content[back_pos - 1] == ':') {
        // Static/module access - find the namespace/module
        size_t ns_end = back_pos - 1;
        while (ns_end > 0 && std::isspace(content[ns_end - 1])) {
          --ns_end;
        }
        
        // Extract namespace name
        size_t ns_start = ns_end;
        while (ns_start > 0 && is_word_char(content[ns_start - 1])) {
          --ns_start;
        }
        
        if (ns_start < ns_end) {
          std::string namespace_name = content.substr(ns_start, ns_end - ns_start);
          return namespace_name + "::" + symbol_name;
        }
      }
    }
    
    // Check if it's a generic instantiation (e.g., Vec<T>)
    if (offset < content.size()) {
      size_t pos = offset + symbol_name.size();
      while (pos < content.size() && std::isspace(content[pos])) {
        ++pos;
      }
      if (pos < content.size() && content[pos] == '<') {
        // It's a generic type - try to find the base type
        for (const auto& decl : ast->declarations) {
          if (decl->get_node_type() == ast::NodeType::STRUCT_DECL ||
              decl->get_node_type() == ast::NodeType::CLASS_DECL) {
            // Try to match with generic types
            // This is simplified - full implementation would parse generic args
          }
        }
      }
    }
    
    return {};
    
  } catch (const std::exception& e) {
    // Return empty on parse error
    return {};
  }
}

}  // namespace

// Keywords for completion
const std::vector<std::string> CompletionProvider::KEYWORDS = {
    "function", "let",    "const",  "mut",      "if",    "else",  "while",
    "for",      "match",  "struct", "enum",     "trait", "impl",  "use",
    "pub",      "return", "break",  "continue", "async", "await", "where",
    "Self",     "self",   "super",  "crate",    "mod"};

// DocumentManager Implementation
void DocumentManager::open_document(const TextDocumentItem& document) {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  documents_[document.uri] = {document.text, document.version,
                              document.language_id};
}

void DocumentManager::close_document(const std::string& uri) {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  documents_.erase(uri);
}

void DocumentManager::change_document(
    const std::string& uri, int version,
    const std::vector<TextDocumentContentChangeEvent>& changes) {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  auto it = documents_.find(uri);
  if (it == documents_.end())
    return;

  it->second.version = version;

  for (const auto& change : changes) {
    if (!change.range.has_value()) {
      // Full document update
      it->second.content = change.text;
    } else {
      // Incremental update
      size_t start_offset = position_to_offset(it->second.content, change.range->start);
      size_t end_offset = position_to_offset(it->second.content, change.range->end);

      start_offset = std::min(start_offset, it->second.content.size());
      end_offset = std::min(end_offset, it->second.content.size());

      if (end_offset < start_offset) {
        end_offset = start_offset;
      }

      it->second.content.replace(start_offset, end_offset - start_offset,
                                change.text);
    }
  }
}

std::optional<std::string> DocumentManager::get_document_content(
    const std::string& uri) const {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  auto it = documents_.find(uri);
  if (it != documents_.end()) {
    return it->second.content;
  }
  return std::nullopt;
}

std::optional<int> DocumentManager::get_document_version(
    const std::string& uri) const {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  auto it = documents_.find(uri);
  if (it != documents_.end()) {
    return it->second.version;
  }
  return std::nullopt;
}

std::vector<std::string> DocumentManager::get_open_documents() const {
  std::lock_guard<std::mutex> lock(documents_mutex_);
  std::vector<std::string> uris;
  for (const auto& [uri, _] : documents_) {
    uris.push_back(uri);
  }
  return uris;
}

// CompletionProvider Implementation
CompletionProvider::CompletionProvider(semantic::types::TypeRegistry& registry,
                                       semantic::SymbolTable& symbol_table)
    : registry_(registry), symbol_table_(symbol_table) {}

std::vector<CompletionItem> CompletionProvider::provide_completion(
    const std::string& uri, Position position,
    const std::string& document_content) {
  std::vector<CompletionItem> items;

  // Extract the word at cursor position
  size_t offset = position_to_offset(document_content, position);
  std::string prefix = extract_word_at_position(document_content, offset);

  // Get different types of completions
  auto keyword_items = get_keyword_completions(prefix);
  auto type_items = get_type_completions(prefix);
  auto symbol_items = get_symbol_completions(prefix);

  items.insert(items.end(), keyword_items.begin(), keyword_items.end());
  items.insert(items.end(), type_items.begin(), type_items.end());
  items.insert(items.end(), symbol_items.begin(), symbol_items.end());

  // Check for method completions (after '.')
  if (offset > 0 && document_content[offset - 1] == '.') {
    // Find the type of the expression before the dot
    std::string type_name =
        infer_type_at_position(document_content, offset - 1);
    if (!type_name.empty()) {
      auto method_items = get_method_completions(type_name, "");
      items.insert(items.end(), method_items.begin(), method_items.end());
    }
  }

  return items;
}

std::vector<CompletionItem> CompletionProvider::get_keyword_completions(
    const std::string& prefix) {
  std::vector<CompletionItem> items;

  for (const auto& keyword : KEYWORDS) {
    if (keyword.starts_with(prefix)) {
      CompletionItem item;
      item.label = keyword;
      item.insert_text = keyword;
      item.kind = 14;  // CompletionItemKind::Keyword
      items.push_back(item);
    }
  }

  return items;
}

std::vector<CompletionItem> CompletionProvider::get_type_completions(
    const std::string& prefix) {
  std::vector<CompletionItem> items;

  // Get registered types from type registry
  auto type_names = registry_.get_all_type_names();
  for (const auto& type_name : type_names) {
    if (type_name.starts_with(prefix)) {
      CompletionItem item;
      item.label = type_name;
      item.insert_text = type_name;
      item.kind = 7;  // CompletionItemKind::Class

      // Add type information
      auto type = registry_.get(type_name);
      if (type) {
        item.detail = type->to_string();
        item.documentation = "Type: " + type_name;
      }

      items.push_back(item);
    }
  }

  return items;
}

std::vector<CompletionItem> CompletionProvider::get_symbol_completions(
    const std::string& prefix) {
  (void)prefix;
  return {};
}

std::vector<CompletionItem> CompletionProvider::get_method_completions(
    const std::string& type_name, const std::string& prefix) {
  std::vector<CompletionItem> items;

  auto type = registry_.get(type_name);
  if (!type)
    return items;

  // Handle different type kinds
  if (type->kind == semantic::types::TypeKind::CLASS) {
    auto class_type =
        std::static_pointer_cast<semantic::types::ClassType>(type);
    auto methods = class_type->get_methods();

    for (const auto& method : methods) {
      if (method->name.starts_with(prefix) && method->is_public) {
        CompletionItem item;
        item.label = method->name;
        item.insert_text = method->name;
        item.kind = 2;  // CompletionItemKind::Method
        item.detail = "method";

        if (method->type) {
          item.documentation = method->type->to_string();
        }

        items.push_back(item);
      }
    }
  } else if (type->kind == semantic::types::TypeKind::TRAIT) {
    auto trait_type =
        std::static_pointer_cast<semantic::types::TraitType>(type);
    auto methods = trait_type->get_required_methods();

    for (const auto& method : methods) {
      if (method->name.starts_with(prefix)) {
        CompletionItem item;
        item.label = method->name;
        item.insert_text = method->name;
        item.kind = 2;  // CompletionItemKind::Method
        item.detail = "trait method";

        if (method->type) {
          item.documentation = method->type->to_string();
        }

        items.push_back(item);
      }
    }
  }

  return items;
}

// DiagnosticsProvider Implementation
DiagnosticsProvider::DiagnosticsProvider(semantic::SemanticAnalyzer& analyzer)
    : analyzer_(analyzer) {}

std::vector<Diagnostic> DiagnosticsProvider::provide_diagnostics(
    const std::string& uri, const std::string& document_content) {
  std::vector<Diagnostic> diagnostics;

  try {
    // Parse and analyze the document
    sivert::Lexer lexer(document_content);
    auto tokens = lexer.tokenize();

    sivert::Parser parser(tokens);
    auto ast = parser.parse();

    // Perform semantic analysis
    analyzer_.analyze(*ast);

    // Convert errors to diagnostics
    for (const auto& error : analyzer_.get_errors()) {
      diagnostics.push_back(convert_error_to_diagnostic(error));
    }

    // Convert warnings to diagnostics
    for (const auto& warning : analyzer_.get_warnings()) {
      diagnostics.push_back(convert_warning_to_diagnostic(warning));
    }

  } catch (const std::exception& e) {
    // Create diagnostic for parse/analysis errors
    Diagnostic diagnostic;
    diagnostic.range = {{0, 0}, {0, 0}};
    diagnostic.severity = 1;  // DiagnosticSeverity::Error
    diagnostic.source = "sivert";
    diagnostic.message = e.what();
    diagnostics.push_back(diagnostic);
  }

  return diagnostics;
}

Diagnostic DiagnosticsProvider::convert_error_to_diagnostic(
    const semantic::SemanticError& error) {
  Diagnostic diagnostic;
  diagnostic.range = {
      {error.position.line - 1, error.position.column - 1},
      {error.position.line - 1, error.position.column + 10}  // Approximate end
  };
  diagnostic.severity = 1;  // DiagnosticSeverity::Error
  diagnostic.code = error.code;
  diagnostic.source = "sivert";
  diagnostic.message = error.what();
  return diagnostic;
}

Diagnostic DiagnosticsProvider::convert_warning_to_diagnostic(
    const semantic::SemanticError& warning) {
  Diagnostic diagnostic;
  diagnostic.range = {
      {warning.position.line - 1, warning.position.column - 1},
      {warning.position.line - 1, warning.position.column + 10}
      // Approximate end
  };
  diagnostic.severity = 2;  // DiagnosticSeverity::Warning
  diagnostic.code = warning.code;
  diagnostic.source = "sivert";
  diagnostic.message = warning.what();
  return diagnostic;
}

// HoverProvider Implementation
HoverProvider::HoverProvider(semantic::types::TypeRegistry& registry,
                             semantic::SymbolTable& symbol_table)
    : registry_(registry), symbol_table_(symbol_table) {}

std::optional<Hover> HoverProvider::provide_hover(
    const std::string& uri, Position position,
    const std::string& document_content) {
  // Extract symbol at position
  size_t offset = position_to_offset(document_content, position);
  std::string symbol_name = extract_word_at_position(document_content, offset);

  if (symbol_name.empty())
    return std::nullopt;

  // Look up symbol information
  auto symbol_info = get_symbol_info(symbol_name);
  if (!symbol_info.empty()) {
    Hover hover;
    hover.contents = symbol_info;
    hover.range = calculate_word_range(document_content, offset);
    return hover;
  }

  // Look up type information
  auto type_info = get_type_info(symbol_name);
  if (!type_info.empty()) {
    Hover hover;
    hover.contents = type_info;
    hover.range = calculate_word_range(document_content, offset);
    return hover;
  }

  return std::nullopt;
}

std::string HoverProvider::get_symbol_info(const std::string& symbol_name) {
  auto symbol = symbol_table_.lookup(symbol_name);
  if (!symbol)
    return "";

  std::stringstream info;
  info << "**" << symbol->name << "**\n\n";

  switch (symbol->kind) {
    case semantic::SymbolKind::FUNCTION:
      info << "Function";
      break;
    case semantic::SymbolKind::VARIABLE:
      info << "Variable";
      break;
    case semantic::SymbolKind::PARAMETER:
      info << "Parameter";
      break;
    case semantic::SymbolKind::CLASS:
      info << "Class";
      break;
    case semantic::SymbolKind::STRUCT:
      info << "Struct";
      break;
    case semantic::SymbolKind::INTERFACE:
      info << "Interface";
      break;
    case semantic::SymbolKind::ENUM:
      info << "Enum";
      break;
    case semantic::SymbolKind::TRAIT:
      info << "Trait";
      break;
    case semantic::SymbolKind::MODULE:
      info << "Module";
      break;
    default:
      info << "Symbol";
      break;
  }

  if (!symbol->type_name.empty()) {
    info << ": `" << symbol->type_name << "`";
  }

  return info.str();
}

// DefinitionProvider Implementation
DefinitionProvider::DefinitionProvider(semantic::SymbolTable& symbol_table)
    : symbol_table_(symbol_table) {}

std::vector<Location> DefinitionProvider::provide_definition(
    const std::string& uri, Position position,
    const std::string& document_content) {
  std::vector<Location> locations;

  // Reuse the helper from refactoring to get the symbol under the cursor if
  // available; otherwise fall back to a simple word extraction.
  std::string symbol_name;
  if (!document_content.empty()) {
    symbol_name = get_symbol_at_position(document_content, position);
  }

  if (symbol_name.empty()) {
    return locations;
  }

  auto symbol = symbol_table_.lookup(symbol_name);
  if (!symbol) {
    return locations;
  }

  Location loc;
  loc.uri = uri;  // Current implementation does not track per-symbol URIs
  loc.range = {{symbol->position.line, symbol->position.column},
               {symbol->position.line,
                symbol->position.column +
                    static_cast<int>(symbol_name.size())}};
  locations.push_back(loc);
  return locations;
}

std::string HoverProvider::get_type_info(const std::string& type_name) {
  auto type = registry_.get(type_name);
  if (!type)
    return "";

  std::stringstream info;
  info << "**" << type_name << "**\n\n";

  switch (type->kind) {
    case semantic::types::TypeKind::PRIMITIVE:
      info << "Primitive type";
      break;
    case semantic::types::TypeKind::CLASS:
      info << "Class type";
      break;
    case semantic::types::TypeKind::TRAIT:
      info << "Trait type";
      break;
    case semantic::types::TypeKind::ENUM:
      info << "Enum type";
      break;
    default:
      info << "Type";
      break;
  }

  info << "\n\nSignature: `" << type->to_string() << "`";

  return info.str();
}

// LSPServer Implementation
LSPServer::LSPServer() {
  // Initialize components
  type_registry_ = std::make_unique<semantic::types::TypeRegistry>();
  symbol_table_ = std::make_unique<semantic::SymbolTable>();
  error_reporter_ = std::make_unique<semantic::ErrorReporter>();
  semantic_analyzer_ = std::make_unique<semantic::SemanticAnalyzer>();

  document_manager_ = std::make_unique<DocumentManager>();
  completion_provider_ =
      std::make_unique<CompletionProvider>(*type_registry_, *symbol_table_);
  diagnostics_provider_ =
      std::make_unique<DiagnosticsProvider>(*semantic_analyzer_);
  hover_provider_ =
      std::make_unique<HoverProvider>(*type_registry_, *symbol_table_);
  definition_provider_ = std::make_unique<DefinitionProvider>(*symbol_table_);
  refactoring_provider_ = std::make_unique<RefactoringProvider>(
      *semantic_analyzer_, *symbol_table_, *type_registry_);
  navigation_provider_ = std::make_unique<NavigationProvider>(
      *symbol_table_, *type_registry_);
  semantic_tokens_provider_ =
      std::make_unique<SemanticTokensProvider>(*semantic_analyzer_);

  setup_handlers();
}

LSPServer::~LSPServer() {
  stop();
}

void LSPServer::start() {
  worker_thread_ = std::thread(&LSPServer::run, this);
}

void LSPServer::stop() {
  shutdown_requested_ = true;
  message_queue_cv_.notify_all();

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }
}

void LSPServer::run() {
  while (!shutdown_requested_) {
    std::string message = read_message();
    if (!message.empty()) {
      handle_message(message);
    }
  }
}

void LSPServer::handle_message(const std::string& message) {
  try {
    json msg = json::parse(message);

    if (msg.contains("method")) {
      std::string method = msg["method"];

      if (msg.contains("id")) {
        // Request
        std::string id = msg["id"];
        auto it = request_handlers_.find(method);
        if (it != request_handlers_.end()) {
          it->second(id, msg.value("params", json::object()));
        } else {
          send_error(id, -32601, "Method not found: " + method);
        }
      } else {
        // Notification
        auto it = notification_handlers_.find(method);
        if (it != notification_handlers_.end()) {
          it->second(msg.value("params", json::object()));
        }
      }
    }
  } catch (const std::exception& e) {
    std::cerr << "Error handling message: " << e.what() << std::endl;
  }
}

void LSPServer::setup_handlers() {
  // Request handlers
  request_handlers_["initialize"] = [this](const std::string& id,
                                           const json& params) {
    handle_initialize(id, params);
  };

  request_handlers_["shutdown"] = [this](const std::string& id,
                                         const json& params) {
    handle_shutdown(id);
  };

  request_handlers_["textDocument/completion"] = [this](const std::string& id,
                                                        const json& params) {
    handle_text_document_completion(id, params);
  };

  request_handlers_["textDocument/hover"] = [this](const std::string& id,
                                                   const json& params) {
    handle_text_document_hover(id, params);
  };

  request_handlers_["textDocument/definition"] = [this](const std::string& id,
                                                        const json& params) {
    handle_text_document_definition(id, params);
  };

  // Additional LSP handlers
  request_handlers_["textDocument/codeAction"] = [this](const std::string& id,
                                                        const json& params) {
    handle_text_document_code_action(id, params);
  };

  request_handlers_["textDocument/references"] = [this](const std::string& id,
                                                        const json& params) {
    handle_text_document_references(id, params);
  };

  request_handlers_["textDocument/documentSymbol"] = [this](const std::string& id,
                                                            const json& params) {
    handle_text_document_document_symbol(id, params);
  };

  request_handlers_["textDocument/semanticTokens/full"] = [this](const std::string& id,
                                                                  const json& params) {
    handle_text_document_semantic_tokens(id, params);
  };

  request_handlers_["textDocument/prepareRename"] = [this](const std::string& id,
                                                            const json& params) {
    handle_text_document_prepare_rename(id, params);
  };

  request_handlers_["textDocument/rename"] = [this](const std::string& id,
                                                    const json& params) {
    handle_text_document_rename(id, params);
  };

  // Notification handlers
  notification_handlers_["initialized"] = [this](const json& params) {
    handle_initialized(params);
  };

  notification_handlers_["exit"] = [this](const json& params) {
    handle_exit();
  };

  notification_handlers_["textDocument/didOpen"] = [this](const json& params) {
    handle_text_document_did_open(params);
  };

  notification_handlers_["textDocument/didChange"] =
      [this](const json& params) {
        handle_text_document_did_change(params);
      };

  notification_handlers_["textDocument/didClose"] = [this](const json& params) {
    handle_text_document_did_close(params);
  };
}

void LSPServer::handle_initialize(const std::string& id, const json& params) {
  json capabilities = {
    {"textDocumentSync", 2},  // Incremental sync
    {"completionProvider", {{"triggerCharacters", {".", "::"}}}},
    {"hoverProvider", true},
    {"definitionProvider", true},
    {"codeActionProvider", true},
    {"referencesProvider", true},
    {"documentSymbolProvider", true},
    {"renameProvider", {{"prepareProvider", true}}},
    {"semanticTokensProvider", {
      {"legend", {
        {"tokenTypes", {"namespace", "type", "class", "enum", "interface", "struct", "typeParameter", "parameter", "variable", "property", "enumMember", "event", "function", "method", "macro", "keyword", "modifier", "comment", "string", "number", "regexp", "operator"}},
        {"tokenModifiers", {"declaration", "definition", "readonly", "static", "deprecated", "abstract", "async", "modification", "documentation", "defaultLibrary"}}
      }},
      {"full", true},
      {"range", false}
    }}
  };

  json result = {{"capabilities", capabilities},
                 {"serverInfo",
                  {{"name", "Sivert Language Server"}, {"version", "0.1.0"}}}};

  send_response(id, result);
}

void LSPServer::handle_initialized(const json& params) {
  initialized_ = true;
}

void LSPServer::handle_shutdown(const std::string& id) {
  shutdown_requested_ = true;
  send_response(id, nullptr);
}

void LSPServer::handle_exit() {
  shutdown_requested_ = true;
}

void LSPServer::handle_text_document_did_open(const json& params) {
  auto text_document = params["textDocument"];

  TextDocumentItem document;
  document.uri = text_document["uri"];
  document.language_id = text_document["languageId"];
  document.version = text_document["version"];
  document.text = text_document["text"];

  document_manager_->open_document(document);
  publish_diagnostics(document.uri);
}

void LSPServer::handle_text_document_did_change(const json& params) {
  auto text_document = params["textDocument"];
  std::string uri = text_document["uri"];
  int version = text_document["version"];

  std::vector<TextDocumentContentChangeEvent> changes;
  for (const auto& change : params["contentChanges"]) {
    TextDocumentContentChangeEvent event;
    event.text = change["text"];

    if (change.contains("range") && !change["range"].is_null()) {
      Range r;
      r.start = {change["range"]["start"]["line"],
                 change["range"]["start"]["character"]};
      r.end = {change["range"]["end"]["line"],
               change["range"]["end"]["character"]};
      event.range = r;
    }

    if (change.contains("rangeLength") && !change["rangeLength"].is_null()) {
      event.range_length = change["rangeLength"].get<int>();
    }

    changes.push_back(event);
  }

  document_manager_->change_document(uri, version, changes);
  publish_diagnostics(uri);
}

void LSPServer::handle_text_document_did_close(const json& params) {
  std::string uri = params["textDocument"]["uri"];
  document_manager_->close_document(uri);
}

void LSPServer::handle_text_document_completion(const std::string& id,
                                                const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::array());
    return;
  }

  auto completions =
      completion_provider_->provide_completion(uri, position, *content);

  json items = json::array();
  for (const auto& completion : completions) {
    json item = {{"label", completion.label},
                 {"insertText", completion.insert_text},
                 {"kind", completion.kind}};

    if (completion.detail) {
      item["detail"] = *completion.detail;
    }

    if (completion.documentation) {
      item["documentation"] = *completion.documentation;
    }

    items.push_back(item);
  }

  send_response(id, items);
}

void LSPServer::handle_text_document_hover(const std::string& id,
                                           const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, nullptr);
    return;
  }

  auto hover = hover_provider_->provide_hover(uri, position, *content);
  if (hover) {
    json result = {{"contents", hover->contents}};

    if (hover->range) {
      result["range"] = {{"start",
                          {{"line", hover->range->start.line},
                           {"character", hover->range->start.character}}},
                         {"end",
                          {{"line", hover->range->end.line},
                           {"character", hover->range->end.character}}}};
    }

    send_response(id, result);
  } else {
    send_response(id, nullptr);
  }
}

void LSPServer::handle_text_document_definition(const std::string& id,
                                                const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::array());
    return;
  }

  auto locations =
      definition_provider_->provide_definition(uri, position, *content);

  json result = json::array();
  for (const auto& loc : locations) {
    result.push_back({{"uri", loc.uri},
                      {"range",
                       {{"start",
                         {{"line", loc.range.start.line},
                          {"character", loc.range.start.character}}},
                        {"end",
                         {{"line", loc.range.end.line},
                          {"character", loc.range.end.character}}}}}});
  }

  send_response(id, result);
}

void LSPServer::handle_text_document_code_action(const std::string& id,
                                                  const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Range range = {{params["range"]["start"]["line"],
                  params["range"]["start"]["character"]},
                 {params["range"]["end"]["line"],
                  params["range"]["end"]["character"]}};

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::array());
    return;
  }

  // Get diagnostics for context
  auto diagnostics = diagnostics_provider_->provide_diagnostics(uri, *content);
  std::vector<Diagnostic> relevant_diagnostics;
  for (const auto& diag : diagnostics) {
    if (diag.range.start.line >= range.start.line &&
        diag.range.end.line <= range.end.line) {
      relevant_diagnostics.push_back(diag);
    }
  }

  // Provide code actions
  auto actions = refactoring_provider_->provide_code_actions(
      uri, range, *content, relevant_diagnostics);

  json result = json::array();
  for (const auto& action : actions) {
    json action_json = {{"title", action.title},
                        {"kind", refactoring_kind_to_string(action.kind)}};
    if (action.is_preferred) {
      action_json["isPreferred"] = true;
    }
    if (action.edit) {
      action_json["edit"] = workspace_edit_to_json(*action.edit);
    }
    result.push_back(action_json);
  }

  send_response(id, result);
}

void LSPServer::handle_text_document_references(const std::string& id,
                                                const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};
  bool include_declaration = params.value("context", json::object())
                                 .value("includeDeclaration", true);

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::array());
    return;
  }

  ReferenceContext context{include_declaration};
  auto references = navigation_provider_->find_references(uri, position, context, *content);

  json result = json::array();
  for (const auto& ref : references) {
    result.push_back({{"uri", ref.uri},
                      {"range",
                       {{"start",
                         {{"line", ref.range.start.line},
                          {"character", ref.range.start.character}}},
                        {"end",
                         {{"line", ref.range.end.line},
                          {"character", ref.range.end.character}}}}}});
  }

  send_response(id, result);
}

void LSPServer::handle_text_document_document_symbol(const std::string& id,
                                                      const json& params) {
  std::string uri = params["textDocument"]["uri"];

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::array());
    return;
  }

  auto symbols = navigation_provider_->provide_document_symbols(uri, *content);

  json result = json::array();
  for (const auto& symbol : symbols) {
    json symbol_json = {{"name", symbol.name},
                       {"kind", symbol.kind},
                       {"range",
                        {{"start",
                          {{"line", symbol.range.start.line},
                           {"character", symbol.range.start.character}}},
                         {"end",
                          {{"line", symbol.range.end.line},
                           {"character", symbol.range.end.character}}}}},
                       {"selectionRange",
                        {{"start",
                          {{"line", symbol.selection_range.start.line},
                           {"character", symbol.selection_range.start.character}}},
                         {"end",
                          {{"line", symbol.selection_range.end.line},
                           {"character", symbol.selection_range.end.character}}}}}};
    if (symbol.detail) {
      symbol_json["detail"] = *symbol.detail;
    }
    result.push_back(symbol_json);
  }

  send_response(id, result);
}

void LSPServer::handle_text_document_semantic_tokens(const std::string& id,
                                                      const json& params) {
  std::string uri = params["textDocument"]["uri"];

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, json::object());
    return;
  }

  auto tokens = semantic_tokens_provider_->provide_semantic_tokens(uri, *content);

  // Encode tokens as LSP semantic tokens (delta encoding)
  std::vector<int> data;
  int prev_line = 0;
  int prev_char = 0;

  for (const auto& token : tokens) {
    int delta_line = token.line - prev_line;
    int delta_char = (delta_line == 0) ? token.start_char - prev_char : token.start_char;

    data.push_back(delta_line);
    data.push_back(delta_char);
    data.push_back(token.length);
    data.push_back(static_cast<int>(token.token_type));
    data.push_back(0);  // modifiers

    prev_line = token.line;
    prev_char = token.start_char;
  }

  json result = {{"data", data}};
  send_response(id, result);
}

void LSPServer::handle_text_document_prepare_rename(const std::string& id,
                                                     const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, nullptr);
    return;
  }

  auto edit = refactoring_provider_->prepare_rename(uri, position, *content);
  if (edit && !edit->changes.empty()) {
    // Return the range of the symbol to be renamed
    auto& first_change = edit->changes.begin()->second[0];
    json result = {{"start",
                     {{"line", first_change.range.start.line},
                      {"character", first_change.range.start.character}}},
                    {"end",
                     {{"line", first_change.range.end.line},
                      {"character", first_change.range.end.character}}}};
    send_response(id, result);
  } else {
    send_response(id, nullptr);
  }
}

void LSPServer::handle_text_document_rename(const std::string& id,
                                            const json& params) {
  std::string uri = params["textDocument"]["uri"];
  Position position = {params["position"]["line"],
                       params["position"]["character"]};
  std::string new_name = params["newName"];

  auto content = document_manager_->get_document_content(uri);
  if (!content) {
    send_response(id, nullptr);
    return;
  }

  auto edit = refactoring_provider_->rename_symbol(uri, position, new_name, *content);
  send_response(id, workspace_edit_to_json(edit));
}

namespace {

std::string refactoring_kind_to_string(RefactoringKind kind) {
  switch (kind) {
    case RefactoringKind::RENAME_SYMBOL:
      return "refactor.rename";
    case RefactoringKind::EXTRACT_FUNCTION:
      return "refactor.extract.function";
    case RefactoringKind::EXTRACT_VARIABLE:
      return "refactor.extract.variable";
    case RefactoringKind::INLINE_FUNCTION:
      return "refactor.inline.function";
    case RefactoringKind::INLINE_VARIABLE:
      return "refactor.inline.variable";
    case RefactoringKind::MOVE_TO_MODULE:
      return "refactor.move";
    case RefactoringKind::CHANGE_SIGNATURE:
      return "refactor.rewrite";
    case RefactoringKind::INTRODUCE_PARAMETER:
      return "refactor.rewrite";
    case RefactoringKind::REMOVE_PARAMETER:
      return "refactor.rewrite";
    case RefactoringKind::CONVERT_TO_TRAIT:
      return "refactor.rewrite";
    case RefactoringKind::IMPLEMENT_TRAIT:
      return "quickfix";
    case RefactoringKind::ADD_MISSING_IMPL:
      return "quickfix";
    default:
      return "refactor";
  }
}

json workspace_edit_to_json(const WorkspaceEdit& edit) {
  json result = json::object();
  if (!edit.changes.empty()) {
    result["changes"] = json::object();
    for (const auto& [uri, edits] : edit.changes) {
      result["changes"][uri] = json::array();
      for (const auto& text_edit : edits) {
        result["changes"][uri].push_back(
            {{"range",
              {{"start",
                {{"line", text_edit.range.start.line},
                 {"character", text_edit.range.start.character}}},
               {"end",
                {{"line", text_edit.range.end.line},
                 {"character", text_edit.range.end.character}}}}},
             {"newText", text_edit.new_text}}});
      }
    }
  }
  return result;
}

}  // namespace

void LSPServer::publish_diagnostics(const std::string& uri) {
  auto content = document_manager_->get_document_content(uri);
  if (!content)
    return;

  auto diagnostics = diagnostics_provider_->provide_diagnostics(uri, *content);

  json diagnostic_array = json::array();
  for (const auto& diagnostic : diagnostics) {
    json diag = {{"range",
                  {{"start",
                    {{"line", diagnostic.range.start.line},
                     {"character", diagnostic.range.start.character}}},
                   {"end",
                    {{"line", diagnostic.range.end.line},
                     {"character", diagnostic.range.end.character}}}}},
                 {"message", diagnostic.message}};

    if (diagnostic.severity) {
      diag["severity"] = *diagnostic.severity;
    }

    if (diagnostic.code) {
      diag["code"] = *diagnostic.code;
    }

    if (diagnostic.source) {
      diag["source"] = *diagnostic.source;
    }

    diagnostic_array.push_back(diag);
  }

  json params = {{"uri", uri}, {"diagnostics", diagnostic_array}};

  send_notification("textDocument/publishDiagnostics", params);
}

void LSPServer::send_response(const std::string& id, const json& result) {
  json response = {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};

  write_message(response.dump());
}

void LSPServer::send_error(const std::string& id, int code,
                           const std::string& message) {
  json response = {{"jsonrpc", "2.0"},
                   {"id", id},
                   {"error", {{"code", code}, {"message", message}}}};

  write_message(response.dump());
}

void LSPServer::send_notification(const std::string& method,
                                  const json& params) {
  json notification = {
      {"jsonrpc", "2.0"}, {"method", method}, {"params", params}};

  write_message(notification.dump());
}

std::string LSPServer::read_message() {
  std::string line;
  int content_length = 0;

  // Read headers
  while (std::getline(std::cin, line) && line != "\r") {
    if (line.starts_with("Content-Length: ")) {
      content_length = std::stoi(line.substr(16));
    }
  }

  if (content_length == 0)
    return "";

  // Read content
  std::string content(content_length, '\0');
  std::cin.read(content.data(), content_length);

  return content;
}

void LSPServer::write_message(const std::string& message) {
  std::cout << "Content-Length: " << message.length() << "\r\n\r\n"
            << message << std::flush;
}

}  // namespace sivert::lsp
