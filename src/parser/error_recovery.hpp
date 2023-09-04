#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_set>
#include <functional>
#include "../lexer/token.hpp"
#include "../semantic/error_reporting.hpp"
#include "ast/ast.hpp"
#include "ast/expressions.hpp"
#include "ast/statements.hpp"
#include "ast/declarations.hpp"

namespace sivert::parser {

// Use core lexer types from namespace sivert
using ::sivert::Token;
using ::sivert::TokenType;

// Recovery strategies for different error types
enum class RecoveryStrategy {
    SKIP_TO_SEMICOLON,      // Skip tokens until semicolon
    SKIP_TO_BRACE,          // Skip tokens until closing brace
    SKIP_TO_KEYWORD,        // Skip tokens until specific keyword
    INSERT_MISSING_TOKEN,   // Insert expected token
    DELETE_UNEXPECTED_TOKEN, // Remove unexpected token
    SYNCHRONIZE_STATEMENT,  // Synchronize to statement boundary
    SYNCHRONIZE_EXPRESSION, // Synchronize to expression boundary
    PANIC_MODE,            // Enter panic mode recovery
    PHRASE_LEVEL           // Phrase-level recovery
};

// Error recovery context
struct RecoveryContext {
    TokenType expected_token;
    TokenType actual_token;
    std::string error_message;
    Position error_position;
    RecoveryStrategy strategy;
    std::vector<TokenType> synchronization_tokens;
    int recovery_cost;
    bool is_fatal;
};

// Recovery action that can be taken
struct RecoveryAction {
    enum class ActionType {
        SKIP_TOKEN,
        INSERT_TOKEN,
        REPLACE_TOKEN,
        SYNCHRONIZE,
        CONTINUE_PARSING
    };
    
    ActionType type;
    TokenType token_type;
    std::string inserted_text;
    int tokens_to_skip;
    Position position;
    std::string description;
};

class ErrorRecoveryEngine {
public:
    ErrorRecoveryEngine(semantic::ErrorReporter& reporter);
    
    // Main recovery methods
    RecoveryAction recover_from_error(const RecoveryContext& context,
                                     const std::vector<Token>& tokens,
                                     size_t current_position);
    
    // Specific recovery strategies
    RecoveryAction skip_to_synchronization_point(const std::vector<Token>& tokens,
                                                 size_t current_position,
                                                 const std::vector<TokenType>& sync_tokens);
    
    RecoveryAction insert_missing_token(TokenType expected_token,
                                       Position position);
    
    RecoveryAction replace_token(TokenType expected_token,
                                TokenType actual_token,
                                Position position);
    
    // Synchronization points for different constructs
    std::vector<TokenType> get_statement_sync_tokens();
    std::vector<TokenType> get_expression_sync_tokens();
    std::vector<TokenType> get_declaration_sync_tokens();
    std::vector<TokenType> get_block_sync_tokens();
    
    // Error analysis and suggestion
    std::vector<std::string> suggest_corrections(const RecoveryContext& context);
    bool is_likely_typo(const std::string& expected, const std::string& actual);
    std::string suggest_typo_correction(const std::string& word);
    
    // Recovery statistics
    void record_recovery(const RecoveryAction& action);
    void print_recovery_statistics();
    
    // Configuration
    void set_max_recovery_attempts(int max_attempts);
    void set_recovery_cost_threshold(int threshold);
    void enable_aggressive_recovery(bool enable);

    // Helper methods exposed for parser integration
    std::string token_type_to_string(TokenType token_type);
    bool tokens_are_similar(TokenType expected, TokenType actual);

private:
    semantic::ErrorReporter& reporter_;
    
    // Recovery state
    int recovery_attempts_;
    int max_recovery_attempts_;
    int recovery_cost_threshold_;
    bool aggressive_recovery_enabled_;
    
    // Recovery statistics
    std::unordered_map<RecoveryStrategy, int> strategy_usage_;
    std::unordered_map<TokenType, int> token_insertion_count_;
    std::unordered_map<TokenType, int> token_skip_count_;
    
    // Helper methods
    int calculate_recovery_cost(const RecoveryAction& action);
    bool is_synchronization_token(TokenType token_type,
                                 const std::vector<TokenType>& sync_tokens);

    // Levenshtein distance for typo detection
    int levenshtein_distance(const std::string& s1, const std::string& s2);
};

// Enhanced parser with error recovery
class RecoveringParser {
public:
    RecoveringParser(const std::vector<Token>& tokens,
                    semantic::ErrorReporter& reporter);
    
    // Parse with error recovery
    std::unique_ptr<ast::Program> parse_with_recovery();
    
    // Recovery-aware parsing methods
    std::unique_ptr<ast::Statement> parse_statement_with_recovery();
    std::unique_ptr<ast::Expression> parse_expression_with_recovery();
    std::unique_ptr<ast::Declaration> parse_declaration_with_recovery();
    
    // Error handling and recovery
    void handle_parse_error(const std::string& message,
                           TokenType expected = TokenType::INVALID);
    
    bool attempt_recovery(RecoveryStrategy strategy);
    void enter_panic_mode();
    void exit_panic_mode();
    
    // Token management with recovery
    bool expect_token(TokenType expected_type);
    bool consume_token(TokenType expected_type);
    void skip_to_token(TokenType target_type);
    void skip_to_any_of(const std::vector<TokenType>& target_types);
    
    // Lookahead with error tolerance
    bool check_token(TokenType type, int lookahead = 0);
    bool check_any_of(const std::vector<TokenType>& types, int lookahead = 0);
    
    // Recovery context management
    void push_recovery_context(const std::string& context_name);
    void pop_recovery_context();
    std::string get_current_context();

private:
    const std::vector<Token>& tokens_;
    semantic::ErrorReporter& reporter_;
    std::unique_ptr<ErrorRecoveryEngine> recovery_engine_;
    
    // Parser state
    size_t current_position_;
    bool in_panic_mode_;
    std::vector<std::string> recovery_context_stack_;
    
    // Recovery tracking
    std::unordered_set<size_t> error_positions_;
    int consecutive_errors_;
    
    // Helper methods
    const Token& current_token();
    const Token& peek_token(int offset = 1);
    bool is_at_end();
    void advance();
    
    // Error reporting with context
    void report_error_with_context(const std::string& message,
                                  const std::string& suggestion = "");
    void apply_recovery_action(const RecoveryAction& action);
    void report_recovery_action(const RecoveryAction& action);

    // Stub parsing methods (to be hooked into the main Parser)
    std::unique_ptr<ast::Statement> parse_statement();
    std::unique_ptr<ast::Expression> parse_expression();
};

// Specialized recovery for different language constructs
class StatementRecovery {
public:
    static RecoveryAction recover_from_statement_error(
        const RecoveryContext& context,
        const std::vector<Token>& tokens,
        size_t position);
    
    static std::vector<TokenType> get_statement_boundaries();
    static bool is_statement_starter(TokenType token_type);
};

class ExpressionRecovery {
public:
    static RecoveryAction recover_from_expression_error(
        const RecoveryContext& context,
        const std::vector<Token>& tokens,
        size_t position);
    
    static std::vector<TokenType> get_expression_boundaries();
    static bool is_expression_starter(TokenType token_type);
    static int get_operator_precedence(TokenType token_type);
};

class DeclarationRecovery {
public:
    static RecoveryAction recover_from_declaration_error(
        const RecoveryContext& context,
        const std::vector<Token>& tokens,
        size_t position);
    
    static std::vector<TokenType> get_declaration_keywords();
    static bool is_declaration_starter(TokenType token_type);
};

// Recovery metrics and analysis
class RecoveryAnalyzer {
public:
    struct RecoveryMetrics {
        int total_errors;
        int successful_recoveries;
        int failed_recoveries;
        double recovery_success_rate;
        std::unordered_map<RecoveryStrategy, int> strategy_effectiveness;
        std::vector<std::string> common_error_patterns;
    };
    
    static RecoveryMetrics analyze_recovery_session(
        const std::vector<RecoveryAction>& actions,
        const std::vector<semantic::SemanticError>& errors);
    
    static std::string generate_recovery_report(const RecoveryMetrics& metrics);
    static std::vector<std::string> suggest_parser_improvements(const RecoveryMetrics& metrics);
};

} // namespace sivert::parser
