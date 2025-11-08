#include "refactoring_provider.hpp"
#include <algorithm>
#include <regex>
#include <sstream>
#include <unordered_set>

namespace sivert::lsp {

namespace {

bool is_word_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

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

std::string extract_text_from_range(const std::string& content, Range range) {
  size_t start_offset = position_to_offset(content, range.start);
  size_t end_offset = position_to_offset(content, range.end);
  if (start_offset >= content.size() || end_offset <= start_offset) {
    return "";
  }
  end_offset = std::min(end_offset, content.size());
  return content.substr(start_offset, end_offset - start_offset);
}

using StringSet = std::unordered_set<std::string>;

StringSet analyze_variable_usage(const std::string& /*code*/) {
  // TODO: integrate with semantic analyzer
  return {};
}

StringSet analyze_variable_definitions(const std::string& /*code*/) {
  // TODO: integrate with semantic analyzer
  return {};
}

std::string infer_expression_type(const std::string& /*expression*/) {
  // TODO: integrate with type inference; empty means "let type be inferred"
  return "";
}

Position find_function_insertion_point(const std::string& content) {
  // Insert at end of document for now
  int line = 0;
  int character = 0;
  for (char c : content) {
    if (c == '\n') {
      ++line;
      character = 0;
    } else {
      ++character;
    }
  }
  return Position{line, character};
}

Position find_variable_insertion_point(const std::string& /*content*/,
                                       Position start) {
  // Simple heuristic: insert at the start position
  return start;
}

std::string get_function_body(const std::string& /*function_name*/) {
  // Placeholder implementation
  return "";
}

std::vector<Location> find_function_calls(const std::string& /*function_name*/) {
  // Placeholder implementation
  return {};
}

std::vector<std::string> parse_function_call_arguments(
    const Location& /*call_site*/, const std::string& /*document_content*/) {
  // Placeholder implementation
  return {};
}

std::string substitute_parameters(
    const std::string& function_body,
    const std::vector<std::string>& /*arguments*/) {
  // Placeholder implementation: return body unchanged
  return function_body;
}

Range get_function_definition_range(const std::string& /*function_name*/) {
  // Placeholder implementation
  return Range{{0, 0}, {0, 0}};
}

std::string join(const std::vector<std::string>& items,
                 const std::string& separator) {
  std::stringstream ss;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      ss << separator;
    }
    ss << items[i];
  }
  return ss.str();
}

}  // namespace

std::string get_symbol_at_position(const std::string& document_content,
                                   Position position) {
  if (document_content.empty()) {
    return "";
  }

  size_t offset = position_to_offset(document_content, position);
  if (offset >= document_content.size()) {
    return "";
  }

  size_t pos = offset;
  if (!is_word_char(document_content[pos]) && pos > 0) {
    --pos;
  }

  size_t start = pos;
  while (start > 0 && is_word_char(document_content[start - 1])) {
    --start;
  }

  size_t end = pos;
  while (end < document_content.size() && is_word_char(document_content[end])) {
    ++end;
  }

  if (end <= start) {
    return "";
  }

  return document_content.substr(start, end - start);
}

// RefactoringProvider Implementation
RefactoringProvider::RefactoringProvider(semantic::SemanticAnalyzer& analyzer,
                                         semantic::SymbolTable& symbol_table,
                                         semantic::types::TypeRegistry& type_registry)
    : analyzer_(analyzer),
      symbol_table_(symbol_table),
      type_registry_(type_registry) {}

std::vector<CodeAction> RefactoringProvider::provide_code_actions(
    const std::string& uri, Range range, const std::string& document_content,
    const std::vector<Diagnostic>& diagnostics) {

  std::vector<CodeAction> actions;

  // Quick fixes for diagnostics
  for (const auto& diagnostic : diagnostics) {
    if (diagnostic.code && *diagnostic.code == "SEMT001") {
      // Type mismatch - suggest conversion
      CodeAction action;
      action.title = "Convert type to match expected";
      action.kind = RefactoringKind::CHANGE_SIGNATURE;
      action.is_preferred = true;
      actions.push_back(action);
    } else if (diagnostic.code && *diagnostic.code == "SEMW001") {
      // Unused variable - suggest removal
      CodeAction action;
      action.title = "Remove unused variable";
      action.kind = RefactoringKind::REMOVE_PARAMETER;
      actions.push_back(action);
    }
  }

  // Extract function/variable actions
  if (range.start.line != range.end.line ||
      range.start.character != range.end.character) {
    // Selection exists - offer extract refactorings
    if (can_extract_function(document_content, range)) {
      CodeAction action;
      action.title = "Extract function";
      action.kind = RefactoringKind::EXTRACT_FUNCTION;
      actions.push_back(action);
    }

    CodeAction extract_var_action;
    extract_var_action.title = "Extract variable";
    extract_var_action.kind = RefactoringKind::EXTRACT_VARIABLE;
    actions.push_back(extract_var_action);
  }

  // Symbol-based actions
  Position cursor_pos = range.start;
  std::string symbol_name =
      get_symbol_at_position(document_content, cursor_pos);

  if (!symbol_name.empty()) {
    auto symbol = symbol_table_.lookup(symbol_name);
    if (symbol) {
      // Rename symbol
      CodeAction rename_action;
      rename_action.title = "Rename symbol";
      rename_action.kind = RefactoringKind::RENAME_SYMBOL;
      actions.push_back(rename_action);

      // Function-specific actions
      if (symbol->kind == semantic::SymbolKind::FUNCTION) {
        if (can_inline_function(symbol_name)) {
          CodeAction inline_action;
          inline_action.title = "Inline function";
          inline_action.kind = RefactoringKind::INLINE_FUNCTION;
          actions.push_back(inline_action);
        }

        CodeAction signature_action;
        signature_action.title = "Change signature";
        signature_action.kind = RefactoringKind::CHANGE_SIGNATURE;
        actions.push_back(signature_action);
      }

      // Type-specific actions
      if (symbol->kind == semantic::SymbolKind::CLASS) {
        CodeAction trait_action;
        trait_action.title = "Convert to trait";
        trait_action.kind = RefactoringKind::CONVERT_TO_TRAIT;
        actions.push_back(trait_action);
      }
    }
  }

  // Missing implementation actions
  CodeAction impl_action;
  impl_action.title = "Add missing trait implementation";
  impl_action.kind = RefactoringKind::ADD_MISSING_IMPL;
  actions.push_back(impl_action);

  return actions;
}

std::optional<WorkspaceEdit> RefactoringProvider::prepare_rename(
    const std::string& uri, Position position,
    const std::string& document_content) {

  std::string symbol_name = get_symbol_at_position(document_content, position);
  if (symbol_name.empty()) {
    return std::nullopt;
  }

  if (!can_rename_symbol(symbol_name, symbol_name)) {
    return std::nullopt;
  }

  // Return placeholder edit to indicate rename is possible
  WorkspaceEdit edit;
  Range symbol_range = get_symbol_range(document_content, position);
  edit.changes[uri] = {{symbol_range, symbol_name}};

  return edit;
}

WorkspaceEdit RefactoringProvider::rename_symbol(
    const std::string& uri, Position position, const std::string& new_name,
    const std::string& document_content) {

  WorkspaceEdit edit;

  std::string old_name = get_symbol_at_position(document_content, position);
  if (old_name.empty() || !can_rename_symbol(old_name, new_name)) {
    return edit;
  }

  // Find all references to the symbol
  std::vector<Location> references = find_all_references(old_name);

  // Group references by file
  std::unordered_map<std::string, std::vector<TextEdit>> file_edits;

  for (const auto& ref : references) {
    TextEdit text_edit;
    text_edit.range = ref.range;
    text_edit.new_text = new_name;
    file_edits[ref.uri].push_back(text_edit);
  }

  edit.changes = file_edits;
  return edit;
}

std::optional<WorkspaceEdit> RefactoringProvider::inline_variable(
    const std::string& /*uri*/, Position /*position*/,
    const std::string& /*document_content*/) {
  // Not implemented yet
  return std::nullopt;
}

std::optional<WorkspaceEdit> RefactoringProvider::change_function_signature(
    const std::string& /*uri*/, Position /*position*/,
    const std::vector<std::string>& /*new_parameters*/,
    const std::string& /*document_content*/) {
  // Not implemented yet
  return std::nullopt;
}

std::optional<WorkspaceEdit> RefactoringProvider::extract_function(
    const std::string& uri, Range selection, const std::string& function_name,
    const std::string& document_content) {

  if (!can_extract_function(document_content, selection)) {
    return std::nullopt;
  }

  WorkspaceEdit edit;

  // Extract the selected code
  std::string selected_code =
      extract_text_from_range(document_content, selection);

  // Analyze variables used in selection (currently stubbed)
  auto used_variables = analyze_variable_usage(selected_code);
  auto defined_variables = analyze_variable_definitions(selected_code);

  // Generate function parameters from used variables
  std::vector<std::string> parameters;
  for (const auto& var : used_variables) {
    if (defined_variables.find(var) == defined_variables.end()) {
      // Variable is used but not defined in selection - make it a parameter
      auto symbol = symbol_table_.lookup(var);
      if (symbol && !symbol->type_name.empty()) {
        parameters.push_back(var + ": " + symbol->type_name);
      }
    }
  }

  // Determine return type
  std::string return_type = "()";  // Default to unit type
  if (!defined_variables.empty()) {
    // If variables are defined, return them as tuple
    std::vector<std::string> return_types;
    for (const auto& var : defined_variables) {
      auto symbol = symbol_table_.lookup(var);
      if (symbol && !symbol->type_name.empty()) {
        return_types.push_back(symbol->type_name);
      }
    }
    if (return_types.size() == 1) {
      return_type = return_types[0];
    } else if (return_types.size() > 1) {
      return_type = "(" + join(return_types, ", ") + ")";
    }
  }

  // Generate function signature
  std::string function_signature =
      generate_function_signature(function_name, parameters, return_type);

  // Generate function body
  std::string function_body =
      "function " + function_signature + " {\n" + selected_code + "\n}";

  // Generate function call
  std::vector<std::string> arguments;
  for (const auto& var : used_variables) {
    if (defined_variables.find(var) == defined_variables.end()) {
      arguments.push_back(var);
    }
  }

  std::string function_call = generate_function_call(function_name, arguments);

  // Create edits
  std::vector<TextEdit> edits;

  // Replace selection with function call
  TextEdit call_edit;
  call_edit.range = selection;
  call_edit.new_text = function_call;
  edits.push_back(call_edit);

  // Insert function definition (find appropriate location)
  Position insert_pos = find_function_insertion_point(document_content);
  TextEdit function_edit;
  function_edit.range = {insert_pos, insert_pos};
  function_edit.new_text = "\n" + function_body + "\n";
  edits.push_back(function_edit);

  edit.changes[uri] = edits;
  return edit;
}

std::optional<WorkspaceEdit> RefactoringProvider::extract_variable(
    const std::string& uri, Range selection, const std::string& variable_name,
    const std::string& document_content) {

  WorkspaceEdit edit;

  std::string selected_expression =
      extract_text_from_range(document_content, selection);

  // Infer type of expression (currently stubbed)
  std::string variable_type = infer_expression_type(selected_expression);

  // Generate variable declaration
  std::string variable_declaration = "let " + variable_name;
  if (!variable_type.empty() && variable_type != "auto") {
    variable_declaration += ": " + variable_type;
  }
  variable_declaration += " = " + selected_expression;

  // Find insertion point for variable declaration
  Position insert_pos =
      find_variable_insertion_point(document_content, selection.start);

  std::vector<TextEdit> edits;

  // Insert variable declaration
  TextEdit declaration_edit;
  declaration_edit.range = {insert_pos, insert_pos};
  declaration_edit.new_text = variable_declaration + "\n";
  edits.push_back(declaration_edit);

  // Replace selection with variable reference
  TextEdit reference_edit;
  reference_edit.range = selection;
  reference_edit.new_text = variable_name;
  edits.push_back(reference_edit);

  edit.changes[uri] = edits;
  return edit;
}

std::optional<WorkspaceEdit> RefactoringProvider::inline_function(
    const std::string& uri, Position position,
    const std::string& document_content) {

  std::string function_name =
      get_symbol_at_position(document_content, position);
  if (!can_inline_function(function_name)) {
    return std::nullopt;
  }

  WorkspaceEdit edit;

  // Find function definition
  auto function_symbol = symbol_table_.lookup(function_name);
  if (!function_symbol) {
    return std::nullopt;
  }

  // Get function body
  std::string function_body = get_function_body(function_name);

  // Find all function calls
  std::vector<Location> call_sites = find_function_calls(function_name);

  std::unordered_map<std::string, std::vector<TextEdit>> file_edits;

  for (const auto& call_site : call_sites) {
    // Parse function call arguments
    std::vector<std::string> arguments =
        parse_function_call_arguments(call_site, document_content);

    // Substitute parameters with arguments in function body
    std::string inlined_body = substitute_parameters(function_body, arguments);

    // Replace function call with inlined body
    TextEdit edit_item;
    edit_item.range = call_site.range;
    edit_item.new_text = "{ " + inlined_body + " }";
    file_edits[call_site.uri].push_back(edit_item);
  }

  // Remove function definition
  Range function_range = get_function_definition_range(function_name);
  TextEdit remove_edit;
  remove_edit.range = function_range;
  remove_edit.new_text = "";
  file_edits[uri].push_back(remove_edit);

  edit.changes = file_edits;
  return edit;
}

std::vector<Location> RefactoringProvider::find_all_references(
    const std::string& symbol_name) {
  std::vector<Location> references;

  // This would integrate with the semantic analyzer to find all references
  // For now, return a placeholder implementation
  auto symbol = symbol_table_.lookup(symbol_name);
  if (symbol) {
    Location loc;
    loc.uri = "file://example.sv";
    loc.range = {{0, 0}, {0, symbol_name.length()}};
    references.push_back(loc);
  }

  return references;
}

bool RefactoringProvider::can_rename_symbol(const std::string& symbol_name,
                                            const std::string& new_name) {
  // Check if symbol exists
  auto symbol = symbol_table_.lookup(symbol_name);
  if (!symbol) {
    return false;
  }

  // Check if new name is valid identifier
  if (new_name.empty() || !std::isalpha(new_name[0]) && new_name[0] != '_') {
    return false;
  }

  for (char c : new_name) {
    if (!std::isalnum(c) && c != '_') {
      return false;
    }
  }

  // Check if new name conflicts with existing symbols
  auto existing = symbol_table_.lookup(new_name);
  if (existing && existing != symbol) {
    return false;
  }

  return true;
}

bool RefactoringProvider::can_extract_function(
    const std::string& document_content, Range selection) {
  std::string selected_text =
      extract_text_from_range(document_content, selection);

  // Check if selection contains complete statements
  if (selected_text.empty()) {
    return false;
  }

  // Basic validation - should contain at least one complete statement
  return selected_text.find(';') != std::string::npos ||
         selected_text.find('{') != std::string::npos;
}

bool RefactoringProvider::can_inline_function(
    const std::string& function_name) {
  // Placeholder implementation: allow inlining only for non-empty names.
  // A future implementation can perform a full analysis of the function
  // body and call sites.
  return !function_name.empty();
}

Range RefactoringProvider::get_symbol_range(
    const std::string& document_content, Position position) {
  Range range{position, position};

  if (document_content.empty()) {
    return range;
  }

  size_t offset = position_to_offset(document_content, position);
  if (offset >= document_content.size()) {
    return range;
  }

  size_t pos = offset;
  if (!is_word_char(document_content[pos]) && pos > 0) {
    --pos;
  }

  size_t start = pos;
  while (start > 0 && is_word_char(document_content[start - 1])) {
    --start;
  }

  size_t end = pos;
  while (end < document_content.size() && is_word_char(document_content[end])) {
    ++end;
  }

  Position start_pos = offset_to_position(document_content, start);
  Position end_pos = offset_to_position(document_content, end);
  return Range{start_pos, end_pos};
}

std::string RefactoringProvider::generate_function_signature(
    const std::string& function_name,
    const std::vector<std::string>& parameters,
    const std::string& return_type) {

  std::stringstream ss;
  ss << function_name << "(";

  for (size_t i = 0; i < parameters.size(); ++i) {
    if (i > 0)
      ss << ", ";
    ss << parameters[i];
  }

  ss << ")";

  if (return_type != "()" && !return_type.empty()) {
    ss << " -> " << return_type;
  }

  return ss.str();
}

std::string RefactoringProvider::generate_function_call(
    const std::string& function_name,
    const std::vector<std::string>& arguments) {
  std::stringstream ss;
  ss << function_name << "(";
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (i > 0) {
      ss << ", ";
    }
    ss << arguments[i];
  }
  ss << ")";
  return ss.str();
}

// NavigationProvider Implementation
NavigationProvider::NavigationProvider(semantic::SymbolTable& symbol_table,
                                       semantic::types::TypeRegistry& type_registry)
    : symbol_table_(symbol_table), type_registry_(type_registry) {}

std::vector<Location> NavigationProvider::find_references(
    const std::string& uri, Position position, const ReferenceContext& context,
    const std::string& document_content) {

  std::vector<Location> references;

  // Get symbol at position
  std::string symbol_name = get_symbol_at_position(document_content, position);
  if (symbol_name.empty()) {
    return references;
  }

  // Find all references to this symbol
  references = find_symbol_references(symbol_name);

  // Include declaration if requested
  if (context.include_declaration) {
    auto symbol = symbol_table_.lookup(symbol_name);
    if (symbol) {
      Location declaration;
      declaration.uri = uri;  // Simplified - would need actual file URI
      declaration.range = {{symbol->position.line, symbol->position.column},
                           {symbol->position.line,
                            symbol->position.column + symbol_name.length()}};
      references.insert(references.begin(), declaration);
    }
  }

  return references;
}

std::vector<Location> NavigationProvider::find_implementations(
    const std::string& uri, Position position,
    const std::string& document_content) {

  std::vector<Location> implementations;

  std::string symbol_name = get_symbol_at_position(document_content, position);
  if (symbol_name.empty()) {
    return implementations;
  }

  // Check if it's a trait
  auto type = type_registry_.get(symbol_name);
  if (type && type->kind == semantic::types::TypeKind::TRAIT) {
    implementations = find_trait_implementations(symbol_name);
  }

  return implementations;
}

std::vector<DocumentSymbol> NavigationProvider::provide_document_symbols(
    const std::string& uri, const std::string& document_content) {

  std::vector<DocumentSymbol> symbols;

  // Parse document and extract symbols
  try {
    sivert::Lexer lexer(document_content);
    auto tokens = lexer.tokenize();

    sivert::Parser parser(tokens);
    auto ast = parser.parse();

    // Convert AST to document symbols
    for (const auto& decl : ast->declarations) {
      symbols.push_back(create_document_symbol(*decl));
    }

  } catch (const std::exception& e) {
    // Return empty symbols on parse error
  }

  return symbols;
}

std::vector<Location> NavigationProvider::find_symbol_references(
    const std::string& /*symbol_name*/) {
  // Placeholder implementation
  return {};
}

std::vector<Location> NavigationProvider::find_trait_implementations(
    const std::string& /*trait_name*/) {
  // Placeholder implementation
  return {};
}

int NavigationProvider::get_symbol_kind(const semantic::Symbol& /*symbol*/) {
  // Placeholder implementation: classify everything as function
  return 12;
}

DocumentSymbol NavigationProvider::create_document_symbol(
    const ast::ASTNode& node) {
  DocumentSymbol symbol;

  // This would be implemented based on the actual AST node types
  symbol.name = "placeholder";
  symbol.kind = 12;  // Function
  symbol.range = {{0, 0}, {1, 0}};
  symbol.selection_range = {{0, 0}, {0, 10}};

  return symbol;
}

std::optional<CallHierarchyItem> NavigationProvider::prepare_call_hierarchy(
    const std::string& uri, Position position,
    const std::string& document_content) {
  CallHierarchyItem item;
  item.name = get_symbol_at_position(document_content, position);
  if (item.name.empty()) {
    return std::nullopt;
  }
  item.kind = 12;  // Function
  item.uri = uri;
  item.range = {{position.line, position.character},
                {position.line, position.character}};
  item.selection_range = item.range;
  return item;
}

std::vector<CallHierarchyIncomingCall> NavigationProvider::incoming_calls(
    const CallHierarchyItem& /*item*/) {
  // Not implemented yet
  return {};
}

std::vector<CallHierarchyOutgoingCall> NavigationProvider::outgoing_calls(
    const CallHierarchyItem& /*item*/) {
  // Not implemented yet
  return {};
}

// SemanticTokensProvider Implementation
SemanticTokensProvider::SemanticTokensProvider(
    semantic::SemanticAnalyzer& analyzer)
    : analyzer_(analyzer) {}

std::vector<SemanticToken> SemanticTokensProvider::provide_semantic_tokens(
    const std::string& uri, const std::string& document_content) {

  std::vector<SemanticToken> tokens;

  try {
    sivert::Lexer lexer(document_content);
    auto lexer_tokens = lexer.tokenize();

    // Perform semantic analysis to get symbol information (best-effort)
    sivert::Parser parser(lexer_tokens);
    auto ast = parser.parse();
    analyzer_.analyze(*ast);

    // Convert lexer tokens to semantic tokens
    for (const auto& token : lexer_tokens) {
      SemanticToken semantic_token;
      semantic_token.line =
          static_cast<int>(token.position.line) - 1;  // LSP uses 0-based lines
      semantic_token.start_char =
          static_cast<int>(token.position.column) - 1;

      // Use the lexeme length when available; fall back to 1 as a minimal span
      semantic_token.length =
          !token.lexeme.empty()
              ? static_cast<int>(token.lexeme.size())
              : 1;

      semantic_token.token_type = get_token_type(token);

      // Symbol-based modifiers are not wired yet; keep this empty for now
      const semantic::Symbol* symbol = nullptr;
      semantic_token.modifiers = get_token_modifiers(token, symbol);

      tokens.push_back(semantic_token);
    }

  } catch (const std::exception& e) {
    // Return empty tokens on error
  }

  return tokens;
}

SemanticTokenType SemanticTokensProvider::get_token_type(
    const sivert::Token& token) {
  switch (token.type) {
    case sivert::TokenType::FUNCTION:
    case sivert::TokenType::IF:
    case sivert::TokenType::ELSE:
    case sivert::TokenType::WHILE:
    case sivert::TokenType::FOR:
    case sivert::TokenType::MATCH:
    case sivert::TokenType::RETURN:
      return SemanticTokenType::KEYWORD;

    case sivert::TokenType::IDENTIFIER:
    case sivert::TokenType::KEYWORD:
      return SemanticTokenType::
          VARIABLE;  // Default, refined by semantic analysis

    case sivert::TokenType::STRING:
      return SemanticTokenType::STRING;

    case sivert::TokenType::INTEGER:
    case sivert::TokenType::FLOAT:
      return SemanticTokenType::NUMBER;

    case sivert::TokenType::PLUS:
    case sivert::TokenType::MINUS:
    case sivert::TokenType::MULTIPLY:
    case sivert::TokenType::DIVIDE:
    case sivert::TokenType::ASSIGN:
      return SemanticTokenType::OPERATOR;

    default:
      return SemanticTokenType::KEYWORD;
  }
}

std::vector<SemanticTokenModifier> SemanticTokensProvider::get_token_modifiers(
    const sivert::Token& token, const semantic::Symbol* symbol) {

  std::vector<SemanticTokenModifier> modifiers;

  return modifiers;
}

}  // namespace sivert::lsp
