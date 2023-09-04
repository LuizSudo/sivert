#include "error_recovery.hpp"
#include <algorithm>
#include <sstream>
#include <unordered_map>

namespace sivert::parser {

// ErrorRecoveryEngine Implementation
ErrorRecoveryEngine::ErrorRecoveryEngine(semantic::ErrorReporter& reporter)
    : reporter_(reporter), recovery_attempts_(0), max_recovery_attempts_(10),
      recovery_cost_threshold_(5), aggressive_recovery_enabled_(false) {}

RecoveryAction ErrorRecoveryEngine::recover_from_error(const RecoveryContext& context,
                                                      const std::vector<Token>& tokens,
                                                      size_t current_position) {
    recovery_attempts_++;
    
    if (recovery_attempts_ > max_recovery_attempts_) {
        // Too many recovery attempts, give up
        return RecoveryAction{
            RecoveryAction::ActionType::CONTINUE_PARSING,
            TokenType::INVALID,
            "",
            0,
            context.error_position,
            "Maximum recovery attempts exceeded"
        };
    }
    
    RecoveryAction action;
    
    switch (context.strategy) {
        case RecoveryStrategy::SKIP_TO_SEMICOLON:
            action = skip_to_synchronization_point(tokens, current_position, 
                {TokenType::SEMICOLON});
            break;
            
        case RecoveryStrategy::SKIP_TO_BRACE:
            action = skip_to_synchronization_point(tokens, current_position,
                {TokenType::RBRACE});
            break;
            
        case RecoveryStrategy::SKIP_TO_KEYWORD:
            action = skip_to_synchronization_point(tokens, current_position,
                context.synchronization_tokens);
            break;
            
        case RecoveryStrategy::INSERT_MISSING_TOKEN:
            action = insert_missing_token(context.expected_token, context.error_position);
            break;
            
        case RecoveryStrategy::DELETE_UNEXPECTED_TOKEN:
            action = RecoveryAction{
                RecoveryAction::ActionType::SKIP_TOKEN,
                context.actual_token,
                "",
                1,
                context.error_position,
                "Skipping unexpected token"
            };
            break;
            
        case RecoveryStrategy::SYNCHRONIZE_STATEMENT:
            action = skip_to_synchronization_point(tokens, current_position,
                get_statement_sync_tokens());
            break;
            
        case RecoveryStrategy::SYNCHRONIZE_EXPRESSION:
            action = skip_to_synchronization_point(tokens, current_position,
                get_expression_sync_tokens());
            break;
            
        case RecoveryStrategy::PANIC_MODE:
            action = skip_to_synchronization_point(tokens, current_position,
                get_declaration_sync_tokens());
            break;
            
        case RecoveryStrategy::PHRASE_LEVEL:
            // Try insert missing token as phrase-level recovery
            action = insert_missing_token(context.expected_token, context.error_position);
            break;
    }
    
    // Calculate and check recovery cost
    int cost = calculate_recovery_cost(action);
    if (cost > recovery_cost_threshold_ && !aggressive_recovery_enabled_) {
        // Recovery too expensive, report error and continue
        reporter_.report_error(context.error_message, context.error_position, "PARSE001");
        action.type = RecoveryAction::ActionType::CONTINUE_PARSING;
    }
    
    record_recovery(action);
    return action;
}

RecoveryAction ErrorRecoveryEngine::skip_to_synchronization_point(
    const std::vector<Token>& tokens,
    size_t current_position,
    const std::vector<TokenType>& sync_tokens) {
    
    size_t skip_count = 0;
    size_t pos = current_position;
    
    while (pos < tokens.size()) {
        if (is_synchronization_token(tokens[pos].type, sync_tokens)) {
            break;
        }
        pos++;
        skip_count++;
    }
    
    return RecoveryAction{
        RecoveryAction::ActionType::SKIP_TOKEN,
        TokenType::INVALID,
        "",
        static_cast<int>(skip_count),
        tokens[current_position].position,
        "Skipping to synchronization point"
    };
}

RecoveryAction ErrorRecoveryEngine::insert_missing_token(TokenType expected_token,
                                                        Position position) {
    std::string token_text = token_type_to_string(expected_token);
    
    return RecoveryAction{
        RecoveryAction::ActionType::INSERT_TOKEN,
        expected_token,
        token_text,
        0,
        position,
        "Inserting missing " + token_text
    };
}

RecoveryAction ErrorRecoveryEngine::replace_token(TokenType expected_token,
                                                 TokenType actual_token,
                                                 Position position) {
    std::string expected_text = token_type_to_string(expected_token);
    std::string actual_text = token_type_to_string(actual_token);
    
    return RecoveryAction{
        RecoveryAction::ActionType::REPLACE_TOKEN,
        expected_token,
        expected_text,
        1,
        position,
        "Replacing " + actual_text + " with " + expected_text
    };
}

std::vector<TokenType> ErrorRecoveryEngine::get_statement_sync_tokens() {
    return {
        TokenType::SEMICOLON,
        TokenType::LBRACE,
        TokenType::RBRACE,
        TokenType::FUNCTION,
        TokenType::LET,
        TokenType::CONST,
        TokenType::IF,
        TokenType::WHILE,
        TokenType::FOR,
        TokenType::RETURN,
        TokenType::BREAK,
        TokenType::CONTINUE
    };
}

std::vector<TokenType> ErrorRecoveryEngine::get_expression_sync_tokens() {
    return {
        TokenType::SEMICOLON,
        TokenType::COMMA,
        TokenType::RPAREN,
        TokenType::RBRACKET,
        TokenType::RBRACE
    };
}

std::vector<TokenType> ErrorRecoveryEngine::get_declaration_sync_tokens() {
    return {
        TokenType::FUNCTION,
        TokenType::STRUCT,
        TokenType::ENUM,
        TokenType::TRAIT,
        TokenType::IMPL,
        TokenType::IMPORT,
        TokenType::EXPORT,
        TokenType::MODULE,
        TokenType::EOF_TOKEN
    };
}

std::vector<TokenType> ErrorRecoveryEngine::get_block_sync_tokens() {
    return {
        TokenType::LBRACE,
        TokenType::RBRACE
    };
}

std::vector<std::string> ErrorRecoveryEngine::suggest_corrections(const RecoveryContext& context) {
    std::vector<std::string> suggestions;
    
    // Check for common typos
    std::string expected_str = token_type_to_string(context.expected_token);
    std::string actual_str = token_type_to_string(context.actual_token);
    
    if (is_likely_typo(expected_str, actual_str)) {
        suggestions.push_back("Did you mean '" + expected_str + "'?");
    }
    
    // Context-specific suggestions
    if (context.expected_token == TokenType::SEMICOLON) {
        suggestions.push_back("Missing semicolon at end of statement");
    } else if (context.expected_token == TokenType::RPAREN) {
        suggestions.push_back("Unmatched parenthesis - missing ')'");
    } else if (context.expected_token == TokenType::RBRACE) {
        suggestions.push_back("Unmatched brace - missing '}'");
    }
    
    // Suggest common fixes based on context
    if (context.actual_token == TokenType::IDENTIFIER) {
        suggestions.push_back("Check if identifier is spelled correctly");
        suggestions.push_back("Ensure identifier is declared before use");
    }
    
    return suggestions;
}

bool ErrorRecoveryEngine::is_likely_typo(const std::string& expected, const std::string& actual) {
    if (expected.empty() || actual.empty()) return false;
    
    int distance = levenshtein_distance(expected, actual);
    int max_length = std::max(expected.length(), actual.length());
    
    // Consider it a typo if edit distance is less than 30% of the longer string
    return distance <= max_length * 0.3;
}

std::string ErrorRecoveryEngine::suggest_typo_correction(const std::string& word) {
    // Simple typo correction - in a real implementation, this would use
    // a dictionary of known keywords and identifiers
    static const std::unordered_map<std::string, std::string> common_typos = {
        {"fucntion", "function"},
        {"retrun", "return"},
        {"lenght", "length"},
        {"widht", "width"},
        {"heigth", "height"},
        {"pubilc", "public"},
        {"privat", "private"},
        {"proteted", "protected"},
        {"viod", "void"},
        {"itn", "int"},
        {"stirng", "string"},
        {"boolen", "boolean"}
    };
    
    auto it = common_typos.find(word);
    if (it != common_typos.end()) {
        return it->second;
    }
    
    return word;
}

void ErrorRecoveryEngine::record_recovery(const RecoveryAction& action) {
    // Update statistics
    if (action.type == RecoveryAction::ActionType::INSERT_TOKEN) {
        token_insertion_count_[action.token_type]++;
    } else if (action.type == RecoveryAction::ActionType::SKIP_TOKEN) {
        token_skip_count_[action.token_type]++;
    }
}

int ErrorRecoveryEngine::calculate_recovery_cost(const RecoveryAction& action) {
    int cost = 0;
    
    switch (action.type) {
        case RecoveryAction::ActionType::SKIP_TOKEN:
            cost = action.tokens_to_skip;
            break;
        case RecoveryAction::ActionType::INSERT_TOKEN:
            cost = 1;
            break;
        case RecoveryAction::ActionType::REPLACE_TOKEN:
            cost = 2;
            break;
        case RecoveryAction::ActionType::SYNCHRONIZE:
            cost = action.tokens_to_skip / 2; // Synchronization is less costly
            break;
        case RecoveryAction::ActionType::CONTINUE_PARSING:
            cost = 0;
            break;
    }
    
    return cost;
}

bool ErrorRecoveryEngine::is_synchronization_token(TokenType token_type,
                                                  const std::vector<TokenType>& sync_tokens) {
    return std::find(sync_tokens.begin(), sync_tokens.end(), token_type) != sync_tokens.end();
}

std::string ErrorRecoveryEngine::token_type_to_string(TokenType token_type) {
    switch (token_type) {
        case TokenType::SEMICOLON: return ";";
        case TokenType::LPAREN: return "(";
        case TokenType::RPAREN: return ")";
        case TokenType::LBRACE: return "{";
        case TokenType::RBRACE: return "}";
        case TokenType::LBRACKET: return "[";
        case TokenType::RBRACKET: return "]";
        case TokenType::COMMA: return ",";
        case TokenType::DOT: return ".";
        case TokenType::FUNCTION: return "function";
        case TokenType::LET: return "let";
        case TokenType::CONST: return "const";
        case TokenType::IF: return "if";
        case TokenType::ELSE: return "else";
        case TokenType::WHILE: return "while";
        case TokenType::FOR: return "for";
        case TokenType::RETURN: return "return";
        case TokenType::BREAK: return "break";
        case TokenType::CONTINUE: return "continue";
        default: return "unknown";
    }
}

int ErrorRecoveryEngine::levenshtein_distance(const std::string& s1, const std::string& s2) {
    const size_t len1 = s1.size(), len2 = s2.size();
    std::vector<std::vector<int>> d(len1 + 1, std::vector<int>(len2 + 1));
    
    d[0][0] = 0;
    for (size_t i = 1; i <= len1; ++i) d[i][0] = i;
    for (size_t i = 1; i <= len2; ++i) d[0][i] = i;
    
    for (size_t i = 1; i <= len1; ++i) {
        for (size_t j = 1; j <= len2; ++j) {
            d[i][j] = std::min({
                d[i - 1][j] + 1,
                d[i][j - 1] + 1,
                d[i - 1][j - 1] + (s1[i - 1] == s2[j - 1] ? 0 : 1)
            });
        }
    }
    
    return d[len1][len2];
}

// RecoveringParser Implementation
RecoveringParser::RecoveringParser(const std::vector<Token>& tokens,
                                  semantic::ErrorReporter& reporter)
    : tokens_(tokens), reporter_(reporter), current_position_(0),
      in_panic_mode_(false), consecutive_errors_(0) {
    recovery_engine_ = std::make_unique<ErrorRecoveryEngine>(reporter);
}

std::unique_ptr<ast::Program> RecoveringParser::parse_with_recovery() {
    auto program = std::make_unique<ast::Program>();
    
    push_recovery_context("program");
    
    while (!is_at_end()) {
        try {
            if (auto decl = parse_declaration_with_recovery()) {
                program->declarations.push_back(std::move(decl));
                consecutive_errors_ = 0; // Reset error count on successful parse
            }
        } catch (const std::exception& e) {
            handle_parse_error(e.what());
            
            // If we're getting too many consecutive errors, enter panic mode
            if (consecutive_errors_ > 3) {
                enter_panic_mode();
            }
        }
    }
    
    pop_recovery_context();
    return program;
}

std::unique_ptr<ast::Statement> RecoveringParser::parse_statement_with_recovery() {
    push_recovery_context("statement");
    
    try {
        // Attempt normal statement parsing
        auto stmt = parse_statement(); // This would call the normal parser method
        pop_recovery_context();
        return stmt;
    } catch (const std::exception& e) {
        handle_parse_error(e.what());
        
        // Attempt recovery
        RecoveryContext context;
        context.error_message = e.what();
        context.error_position = current_token().position;
        context.strategy = RecoveryStrategy::SYNCHRONIZE_STATEMENT;
        
        auto action = recovery_engine_->recover_from_error(context, tokens_, current_position_);
        apply_recovery_action(action);
        
        pop_recovery_context();
        return nullptr; // Return null to indicate failed parse
    }
}

std::unique_ptr<ast::Expression> RecoveringParser::parse_expression_with_recovery() {
    push_recovery_context("expression");
    
    try {
        auto expr = parse_expression(); // This would call the normal parser method
        pop_recovery_context();
        return expr;
    } catch (const std::exception& e) {
        handle_parse_error(e.what());
        
        RecoveryContext context;
        context.error_message = e.what();
        context.error_position = current_token().position;
        context.strategy = RecoveryStrategy::SYNCHRONIZE_EXPRESSION;
        
        auto action = recovery_engine_->recover_from_error(context, tokens_, current_position_);
        apply_recovery_action(action);
        
        pop_recovery_context();
        return nullptr;
    }
}

void RecoveringParser::handle_parse_error(const std::string& message,
                                         TokenType expected) {
    consecutive_errors_++;
    
    // Check if we've already reported an error at this position
    if (error_positions_.find(current_position_) != error_positions_.end()) {
        return; // Don't report duplicate errors
    }
    
    error_positions_.insert(current_position_);
    
    std::string context_info = get_current_context();
    std::string full_message = message;
    if (!context_info.empty()) {
        full_message += " (in " + context_info + ")";
    }
    
    // Generate suggestions
    RecoveryContext context;
    context.error_message = message;
    context.expected_token = expected;
    context.actual_token = current_token().type;
    context.error_position = current_token().position;
    
    auto suggestions = recovery_engine_->suggest_corrections(context);
    std::string suggestion_text;
    if (!suggestions.empty()) {
        suggestion_text = suggestions[0]; // Use the first suggestion
    }
    
    report_error_with_context(full_message, suggestion_text);
}

bool RecoveringParser::expect_token(TokenType expected_type) {
    if (check_token(expected_type)) {
        advance();
        return true;
    }
    
    // Token not found, attempt recovery
    RecoveryContext context;
    context.expected_token = expected_type;
    context.actual_token = current_token().type;
    context.error_position = current_token().position;
    context.error_message = "Expected " + recovery_engine_->token_type_to_string(expected_type) +
                           " but found " + recovery_engine_->token_type_to_string(current_token().type);
    context.strategy = RecoveryStrategy::INSERT_MISSING_TOKEN;
    
    auto action = recovery_engine_->recover_from_error(context, tokens_, current_position_);
    apply_recovery_action(action);
    
    return action.type != RecoveryAction::ActionType::CONTINUE_PARSING;
}

void RecoveringParser::skip_to_token(TokenType target_type) {
    while (!is_at_end() && !check_token(target_type)) {
        advance();
    }
}

void RecoveringParser::skip_to_any_of(const std::vector<TokenType>& target_types) {
    while (!is_at_end()) {
        if (check_any_of(target_types)) {
            break;
        }
        advance();
    }
}

void RecoveringParser::enter_panic_mode() {
    if (in_panic_mode_) return;
    
    in_panic_mode_ = true;
    reporter_.report_warning("Entering panic mode recovery", current_token().position, "PARSE002");
    
    // Skip to a safe synchronization point
    skip_to_any_of(recovery_engine_->get_declaration_sync_tokens());
}

void RecoveringParser::exit_panic_mode() {
    if (!in_panic_mode_) return;
    
    in_panic_mode_ = false;
    consecutive_errors_ = 0;
    reporter_.report_warning("Exiting panic mode recovery", current_token().position,
                             "PARSE003");
}

void RecoveringParser::push_recovery_context(const std::string& context_name) {
    recovery_context_stack_.push_back(context_name);
}

void RecoveringParser::pop_recovery_context() {
    if (!recovery_context_stack_.empty()) {
        recovery_context_stack_.pop_back();
    }
}

std::string RecoveringParser::get_current_context() {
    if (recovery_context_stack_.empty()) {
        return "";
    }
    
    std::stringstream ss;
    for (size_t i = 0; i < recovery_context_stack_.size(); ++i) {
        if (i > 0) ss << " -> ";
        ss << recovery_context_stack_[i];
    }
    return ss.str();
}

const Token& RecoveringParser::current_token() {
    if (current_position_ >= tokens_.size()) {
        static Token eof_token(TokenType::EOF_TOKEN, Position{}, "");
        return eof_token;
    }
    return tokens_[current_position_];
}

bool RecoveringParser::is_at_end() {
    return current_position_ >= tokens_.size() || 
           current_token().type == TokenType::EOF_TOKEN;
}

void RecoveringParser::advance() {
    if (!is_at_end()) {
        current_position_++;
    }
}

bool RecoveringParser::check_token(TokenType type, int lookahead) {
    size_t pos = current_position_ + lookahead;
    if (pos >= tokens_.size()) return false;
    return tokens_[pos].type == type;
}

bool RecoveringParser::check_any_of(const std::vector<TokenType>& types, int lookahead) {
    for (auto type : types) {
        if (check_token(type, lookahead)) {
            return true;
        }
    }
    return false;
}

void RecoveringParser::report_error_with_context(const std::string& message,
                                                const std::string& suggestion) {
    std::string full_message = message;
    if (!suggestion.empty()) {
        full_message += "\nSuggestion: " + suggestion;
    }
    
    reporter_.report_error(full_message, current_token().position, "PARSE001", suggestion);
}

void RecoveringParser::apply_recovery_action(const RecoveryAction& action) {
    switch (action.type) {
        case RecoveryAction::ActionType::SKIP_TOKEN:
            for (int i = 0; i < action.tokens_to_skip && !is_at_end(); ++i) {
                advance();
            }
            break;
            
        case RecoveryAction::ActionType::INSERT_TOKEN:
            // Token insertion is handled conceptually - we continue parsing
            // as if the token was there
            break;
            
        case RecoveryAction::ActionType::REPLACE_TOKEN:
            advance(); // Skip the incorrect token
            break;
            
        case RecoveryAction::ActionType::SYNCHRONIZE:
            skip_to_any_of(recovery_engine_->get_statement_sync_tokens());
            break;
            
        case RecoveryAction::ActionType::CONTINUE_PARSING:
            // Do nothing, just continue
            break;
    }
    
    report_recovery_action(action);
}

void RecoveringParser::report_recovery_action(const RecoveryAction& action) {
    if (!action.description.empty()) {
        reporter_.report_warning("Recovery: " + action.description, action.position,
                                 "PARSE004");
    }
}

std::unique_ptr<ast::Declaration> RecoveringParser::parse_declaration_with_recovery() {
    push_recovery_context("declaration");
    
    try {
        // Stub: would call the normal parser method
        pop_recovery_context();
        return nullptr;
    } catch (const std::exception& e) {
        handle_parse_error(e.what());
        
        RecoveryContext context;
        context.error_message = e.what();
        context.error_position = current_token().position;
        context.strategy = RecoveryStrategy::PANIC_MODE;
        
        auto action = recovery_engine_->recover_from_error(context, tokens_, current_position_);
        apply_recovery_action(action);
        
        pop_recovery_context();
        return nullptr;
    }
}

// Stub methods for compilation
std::unique_ptr<ast::Statement> RecoveringParser::parse_statement() {
    return nullptr;
}

std::unique_ptr<ast::Expression> RecoveringParser::parse_expression() {
    return nullptr;
}

bool RecoveringParser::consume_token(TokenType expected_type) {
    return expect_token(expected_type);
}

const Token& RecoveringParser::peek_token(int offset) {
    size_t pos = current_position_ + offset;
    if (pos >= tokens_.size()) {
        static Token eof_token(TokenType::EOF_TOKEN, Position{}, "");
        return eof_token;
    }
    return tokens_[pos];
}

bool RecoveringParser::attempt_recovery(RecoveryStrategy strategy) {
    RecoveryContext context;
    context.strategy = strategy;
    context.error_position = current_token().position;
    context.expected_token = TokenType::INVALID;
    context.actual_token = current_token().type;
    
    auto action = recovery_engine_->recover_from_error(context, tokens_, current_position_);
    apply_recovery_action(action);
    
    return action.type != RecoveryAction::ActionType::CONTINUE_PARSING;
}

void ErrorRecoveryEngine::set_max_recovery_attempts(int max_attempts) {
    max_recovery_attempts_ = max_attempts;
}

void ErrorRecoveryEngine::set_recovery_cost_threshold(int threshold) {
    recovery_cost_threshold_ = threshold;
}

void ErrorRecoveryEngine::enable_aggressive_recovery(bool enable) {
    aggressive_recovery_enabled_ = enable;
}

void ErrorRecoveryEngine::print_recovery_statistics() {
    // Stub for printing statistics
}

bool ErrorRecoveryEngine::tokens_are_similar(TokenType expected, TokenType actual) {
    // Simple similarity check
    return expected == actual;
}

} // namespace sivert::parser
