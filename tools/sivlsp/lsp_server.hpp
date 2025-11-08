#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

#include "../../src/lexer/lexer.hpp"
#include "../../src/parser/parser.hpp"
#include "../../src/semantic/analyzer.hpp"
#include "../../src/semantic/type_system/type_registry.hpp"

namespace sivert::lsp {

class RefactoringProvider;
class NavigationProvider;
class SemanticTokensProvider;

// LSP Protocol Types
struct Position {
  int line;
  int character;
};

struct Range {
  Position start;
  Position end;
};

struct Location {
  std::string uri;
  Range range;
};

struct TextDocumentIdentifier {
  std::string uri;
};

struct VersionedTextDocumentIdentifier : TextDocumentIdentifier {
  int version;
};

struct TextDocumentItem {
  std::string uri;
  std::string language_id;
  int version;
  std::string text;
};

struct TextDocumentContentChangeEvent {
  std::optional<Range> range;
  std::optional<int> range_length;
  std::string text;
};

struct CompletionItem {
  std::string label;
  std::optional<std::string> detail;
  std::optional<std::string> documentation;
  std::string insert_text;
  int kind;  // CompletionItemKind
};

struct Diagnostic {
  Range range;
  std::optional<int> severity;  // DiagnosticSeverity
  std::optional<std::string> code;
  std::optional<std::string> source;
  std::string message;
};

struct Hover {
  std::string contents;
  std::optional<Range> range;
};

// LSP Message Types
struct LSPMessage {
  std::string jsonrpc = "2.0";
  std::optional<std::string> id;
  std::optional<std::string> method;
  std::optional<nlohmann::json> params;
  std::optional<nlohmann::json> result;
  std::optional<nlohmann::json> error;
};

// Document State Management
class DocumentManager {
 public:
  void open_document(const TextDocumentItem& document);
  void close_document(const std::string& uri);
  void change_document(
      const std::string& uri, int version,
      const std::vector<TextDocumentContentChangeEvent>& changes);

  std::optional<std::string> get_document_content(const std::string& uri) const;
  std::optional<int> get_document_version(const std::string& uri) const;
  std::vector<std::string> get_open_documents() const;

 private:
  struct DocumentState {
    std::string content;
    int version;
    std::string language_id;
  };

  mutable std::mutex documents_mutex_;
  std::unordered_map<std::string, DocumentState> documents_;
};

// Completion Provider
class CompletionProvider {
 public:
  CompletionProvider(semantic::types::TypeRegistry& registry,
                     semantic::SymbolTable& symbol_table);

  std::vector<CompletionItem> provide_completion(
      const std::string& uri, Position position,
      const std::string& document_content);

 private:
  std::vector<CompletionItem> get_keyword_completions(
      const std::string& prefix);
  std::vector<CompletionItem> get_type_completions(const std::string& prefix);
  std::vector<CompletionItem> get_symbol_completions(const std::string& prefix);
  std::vector<CompletionItem> get_method_completions(
      const std::string& type_name, const std::string& prefix);

  semantic::types::TypeRegistry& registry_;
  semantic::SymbolTable& symbol_table_;

  static const std::vector<std::string> KEYWORDS;
};

// Diagnostics Provider
class DiagnosticsProvider {
 public:
  DiagnosticsProvider(semantic::SemanticAnalyzer& analyzer);

  std::vector<Diagnostic> provide_diagnostics(
      const std::string& uri, const std::string& document_content);

 private:
  Diagnostic convert_error_to_diagnostic(const semantic::SemanticError& error);
  Diagnostic convert_warning_to_diagnostic(
      const semantic::SemanticError& warning);

  semantic::SemanticAnalyzer& analyzer_;
};

// Hover Provider
class HoverProvider {
 public:
  HoverProvider(semantic::types::TypeRegistry& registry,
                semantic::SymbolTable& symbol_table);

  std::optional<Hover> provide_hover(const std::string& uri, Position position,
                                     const std::string& document_content);

 private:
  std::string get_symbol_info(const std::string& symbol_name);
  std::string get_type_info(const std::string& type_name);

  semantic::types::TypeRegistry& registry_;
  semantic::SymbolTable& symbol_table_;
};

// Definition Provider
class DefinitionProvider {
 public:
  DefinitionProvider(semantic::SymbolTable& symbol_table);

  std::vector<Location> provide_definition(const std::string& uri,
                                           Position position,
                                           const std::string& document_content);

 private:
  semantic::SymbolTable& symbol_table_;
};

// Main LSP Server
class LSPServer {
 public:
  LSPServer();
  ~LSPServer();

  // Server lifecycle
  void start();
  void stop();
  void run();

  // Message handling
  void handle_message(const std::string& message);
  void send_response(const std::string& id, const nlohmann::json& result);
  void send_error(const std::string& id, int code, const std::string& message);
  void send_notification(const std::string& method,
                         const nlohmann::json& params);

 private:
  // Initialize handlers
  void setup_handlers();

  // LSP Method handlers
  void handle_initialize(const std::string& id, const nlohmann::json& params);
  void handle_initialized(const nlohmann::json& params);
  void handle_shutdown(const std::string& id);
  void handle_exit();

  // Text document handlers
  void handle_text_document_did_open(const nlohmann::json& params);
  void handle_text_document_did_change(const nlohmann::json& params);
  void handle_text_document_did_close(const nlohmann::json& params);
  void handle_text_document_completion(const std::string& id,
                                       const nlohmann::json& params);
  void handle_text_document_hover(const std::string& id,
                                  const nlohmann::json& params);
  void handle_text_document_definition(const std::string& id,
                                       const nlohmann::json& params);
  void handle_text_document_code_action(const std::string& id,
                                        const nlohmann::json& params);
  void handle_text_document_references(const std::string& id,
                                      const nlohmann::json& params);
  void handle_text_document_document_symbol(const std::string& id,
                                            const nlohmann::json& params);
  void handle_text_document_semantic_tokens(const std::string& id,
                                            const nlohmann::json& params);
  void handle_text_document_prepare_rename(const std::string& id,
                                           const nlohmann::json& params);
  void handle_text_document_rename(const std::string& id,
                                   const nlohmann::json& params);

  // Workspace handlers
  void handle_workspace_did_change_configuration(const nlohmann::json& params);

  // Utility methods
  void publish_diagnostics(const std::string& uri);
  std::string read_message();
  void write_message(const std::string& message);
  Position offset_to_position(const std::string& content, size_t offset);
  size_t position_to_offset(const std::string& content, Position position);

  // Server state
  bool initialized_ = false;
  bool shutdown_requested_ = false;
  std::thread worker_thread_;
  std::mutex message_queue_mutex_;
  std::condition_variable message_queue_cv_;
  std::queue<std::string> message_queue_;

  // LSP Components
  std::unique_ptr<DocumentManager> document_manager_;
  std::unique_ptr<CompletionProvider> completion_provider_;
  std::unique_ptr<DiagnosticsProvider> diagnostics_provider_;
  std::unique_ptr<HoverProvider> hover_provider_;
  std::unique_ptr<DefinitionProvider> definition_provider_;
  std::unique_ptr<RefactoringProvider> refactoring_provider_;
  std::unique_ptr<NavigationProvider> navigation_provider_;
  std::unique_ptr<SemanticTokensProvider> semantic_tokens_provider_;

  // Sivert Components
  std::unique_ptr<semantic::types::TypeRegistry> type_registry_;
  std::unique_ptr<semantic::SymbolTable> symbol_table_;
  std::unique_ptr<semantic::ErrorReporter> error_reporter_;
  std::unique_ptr<semantic::SemanticAnalyzer> semantic_analyzer_;
  std::unique_ptr<sivert::Lexer> lexer_;
  std::unique_ptr<sivert::Parser> parser_;

  // Message handlers
  std::unordered_map<std::string, std::function<void(const std::string&,
                                                     const nlohmann::json&)>>
      request_handlers_;
  std::unordered_map<std::string, std::function<void(const nlohmann::json&)>>
      notification_handlers_;
};

}  // namespace sivert::lsp
