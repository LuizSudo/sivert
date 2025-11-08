#pragma once

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "../../src/parser/ast/ast.hpp"
#include "../../src/semantic/analyzer.hpp"
#include "lsp_server.hpp"

namespace sivert::lsp {

// Helper: get symbol name at a given position in a document
std::string get_symbol_at_position(const std::string& document_content,
                                   Position position);

// Refactoring types
enum class RefactoringKind {
  RENAME_SYMBOL,
  EXTRACT_FUNCTION,
  EXTRACT_VARIABLE,
  INLINE_FUNCTION,
  INLINE_VARIABLE,
  MOVE_TO_MODULE,
  CHANGE_SIGNATURE,
  INTRODUCE_PARAMETER,
  REMOVE_PARAMETER,
  CONVERT_TO_TRAIT,
  IMPLEMENT_TRAIT,
  ADD_MISSING_IMPL
};

// Text edit for refactoring
struct TextEdit {
  Range range;
  std::string new_text;
};

// Workspace edit containing multiple file changes
struct WorkspaceEdit {
  std::unordered_map<std::string, std::vector<TextEdit>> changes;
  std::vector<std::string> created_files;
  std::vector<std::string> deleted_files;
  std::vector<std::pair<std::string, std::string>> renamed_files;
};

// Code action for refactoring
struct CodeAction {
  std::string title;
  RefactoringKind kind;
  std::optional<WorkspaceEdit> edit;
  std::optional<std::string> command;
  std::vector<Diagnostic> diagnostics;
  bool is_preferred = false;
};

// Symbol information for navigation
struct SymbolInformation {
  std::string name;
  int kind;  // SymbolKind
  Location location;
  std::optional<std::string> container_name;
  std::vector<SymbolInformation> children;
};

// Document symbol for outline
struct DocumentSymbol {
  std::string name;
  std::optional<std::string> detail;
  int kind;  // SymbolKind
  Range range;
  Range selection_range;
  std::vector<DocumentSymbol> children;
};

// Reference information
struct ReferenceContext {
  bool include_declaration = true;
};

// Forward declarations for call hierarchy types
struct CallHierarchyItem;
struct CallHierarchyIncomingCall;
struct CallHierarchyOutgoingCall;

class RefactoringProvider {
 public:
  RefactoringProvider(semantic::SemanticAnalyzer& analyzer,
                      semantic::SymbolTable& symbol_table,
                      semantic::types::TypeRegistry& type_registry);

  // Code actions and refactoring
  std::vector<CodeAction> provide_code_actions(
      const std::string& uri, Range range, const std::string& document_content,
      const std::vector<Diagnostic>& diagnostics);

  // Rename symbol
  std::optional<WorkspaceEdit> prepare_rename(
      const std::string& uri, Position position,
      const std::string& document_content);

  WorkspaceEdit rename_symbol(const std::string& uri, Position position,
                              const std::string& new_name,
                              const std::string& document_content);

  // Extract refactorings
  std::optional<WorkspaceEdit> extract_function(
      const std::string& uri, Range selection, const std::string& function_name,
      const std::string& document_content);

  std::optional<WorkspaceEdit> extract_variable(
      const std::string& uri, Range selection, const std::string& variable_name,
      const std::string& document_content);

  // Inline refactorings
  std::optional<WorkspaceEdit> inline_function(
      const std::string& uri, Position position,
      const std::string& document_content);

  std::optional<WorkspaceEdit> inline_variable(
      const std::string& uri, Position position,
      const std::string& document_content);

  // Signature changes
  std::optional<WorkspaceEdit> change_function_signature(
      const std::string& uri, Position position,
      const std::vector<std::string>& new_parameters,
      const std::string& document_content);

 private:
  semantic::SemanticAnalyzer& analyzer_;
  semantic::SymbolTable& symbol_table_;
  semantic::types::TypeRegistry& type_registry_;

  // Helper methods
  std::vector<Location> find_all_references(const std::string& symbol_name);
  Range get_symbol_range(const std::string& document_content,
                         Position position);

  // Refactoring validation
  bool can_rename_symbol(const std::string& symbol_name,
                         const std::string& new_name);
  bool can_extract_function(const std::string& document_content,
                            Range selection);
  bool can_inline_function(const std::string& function_name);

  // Code generation
  std::string generate_function_signature(
      const std::string& function_name,
      const std::vector<std::string>& parameters,
      const std::string& return_type);

  std::string generate_function_call(const std::string& function_name,
                                     const std::vector<std::string>& arguments);
};

class NavigationProvider {
 public:
  NavigationProvider(semantic::SymbolTable& symbol_table,
                     semantic::types::TypeRegistry& type_registry);

  // Symbol navigation
  std::vector<Location> find_references(const std::string& uri,
                                        Position position,
                                        const ReferenceContext& context,
                                        const std::string& document_content);

  std::vector<Location> find_implementations(
      const std::string& uri, Position position,
      const std::string& document_content);

  std::vector<Location> find_type_definition(
      const std::string& uri, Position position,
      const std::string& document_content);

  // Document symbols
  std::vector<DocumentSymbol> provide_document_symbols(
      const std::string& uri, const std::string& document_content);

  std::vector<SymbolInformation> provide_workspace_symbols(
      const std::string& query);

  // Call hierarchy
  std::optional<CallHierarchyItem> prepare_call_hierarchy(
      const std::string& uri, Position position,
      const std::string& document_content);

  std::vector<CallHierarchyIncomingCall> incoming_calls(
      const CallHierarchyItem& item);
  std::vector<CallHierarchyOutgoingCall> outgoing_calls(
      const CallHierarchyItem& item);

 private:
  semantic::SymbolTable& symbol_table_;
  semantic::types::TypeRegistry& type_registry_;

  // Helper methods
  std::vector<Location> find_symbol_references(const std::string& symbol_name);
  std::vector<Location> find_trait_implementations(
      const std::string& trait_name);
  DocumentSymbol create_document_symbol(const ast::ASTNode& node);
  int get_symbol_kind(const semantic::Symbol& symbol);
};

// Call hierarchy support
struct CallHierarchyItem {
  std::string name;
  int kind;  // SymbolKind
  std::vector<std::string> tags;
  std::optional<std::string> detail;
  std::string uri;
  Range range;
  Range selection_range;
  std::optional<std::string> data;
};

struct CallHierarchyIncomingCall {
  CallHierarchyItem from;
  std::vector<Range> from_ranges;
};

struct CallHierarchyOutgoingCall {
  CallHierarchyItem to;
  std::vector<Range> from_ranges;
};

// Semantic tokens support
enum class SemanticTokenType {
  NAMESPACE = 0,
  TYPE = 1,
  CLASS = 2,
  ENUM = 3,
  INTERFACE = 4,
  STRUCT = 5,
  TYPE_PARAMETER = 6,
  PARAMETER = 7,
  VARIABLE = 8,
  PROPERTY = 9,
  ENUM_MEMBER = 10,
  EVENT = 11,
  FUNCTION = 12,
  METHOD = 13,
  MACRO = 14,
  KEYWORD = 15,
  MODIFIER = 16,
  COMMENT = 17,
  STRING = 18,
  NUMBER = 19,
  REGEXP = 20,
  OPERATOR = 21
};

enum class SemanticTokenModifier {
  DECLARATION = 0,
  DEFINITION = 1,
  READONLY = 2,
  STATIC = 3,
  DEPRECATED = 4,
  ABSTRACT = 5,
  ASYNC = 6,
  MODIFICATION = 7,
  DOCUMENTATION = 8,
  DEFAULT_LIBRARY = 9
};

struct SemanticToken {
  int line;
  int start_char;
  int length;
  SemanticTokenType token_type;
  std::vector<SemanticTokenModifier> modifiers;
};

class SemanticTokensProvider {
 public:
  SemanticTokensProvider(semantic::SemanticAnalyzer& analyzer);

  std::vector<SemanticToken> provide_semantic_tokens(
      const std::string& uri, const std::string& document_content);

  std::vector<SemanticToken> provide_semantic_tokens_range(
      const std::string& uri, Range range, const std::string& document_content);

 private:
  semantic::SemanticAnalyzer& analyzer_;

  SemanticTokenType get_token_type(const sivert::Token& token);
  std::vector<SemanticTokenModifier> get_token_modifiers(
      const sivert::Token& token, const semantic::Symbol* symbol);
};

}  // namespace sivert::lsp
