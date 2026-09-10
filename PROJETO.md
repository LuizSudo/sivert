# Estrutura do Código Fonte - Compilador Sivert

## Estrutura de Diretórios

```
sivert/
├── CMakeLists.txt                    # Build system principal
├── README.md
├── LICENSE
├── VERSION
├── .gitignore
├── 
├── src/                              # Código fonte principal
│   ├── main.cpp                      # Entry point do compilador
│   ├── 
│   ├── lexer/                        # Análise Léxica
│   │   ├── lexer.hpp
│   │   ├── lexer.cpp
│   │   ├── token.hpp
│   │   ├── token.cpp
│   │   └── keywords.hpp
│   │
│   ├── parser/                       # Análise Sintática
│   │   ├── parser.hpp
│   │   ├── parser.cpp
│   │   ├── ast/                      # Abstract Syntax Tree
│   │   │   ├── ast.hpp
│   │   │   ├── ast_node.hpp
│   │   │   ├── ast_node.cpp
│   │   │   ├── expressions.hpp
│   │   │   ├── expressions.cpp
│   │   │   ├── statements.hpp
│   │   │   ├── statements.cpp
│   │   │   └── declarations.hpp
│   │   │   └── declarations.cpp
│   │   └── grammar.def               # Definição da gramática
│   │
│   ├── semantic/                     # Análise Semântica
│   │   ├── analyzer.hpp
│   │   ├── analyzer.cpp
│   │   ├── type_system/
│   │   │   ├── type_checker.hpp
│   │   │   ├── type_checker.cpp
│   │   │   ├── type_registry.hpp
│   │   │   ├── type_registry.cpp
│   │   │   ├── type_inference.hpp
│   │   │   └── type_inference.cpp
│   │   ├── symbol_table/
│   │   │   ├── symbol_table.hpp
│   │   │   ├── symbol_table.cpp
│   │   │   ├── scope.hpp
│   │   │   └── scope.cpp
│   │   └── error_reporting.hpp
│   │   └── error_reporting.cpp
│   │
│   ├── memory/                       # Sistema de Gerenciamento de Memória
│   │   ├── ownership_analyzer.hpp
│   │   ├── ownership_analyzer.cpp
│   │   ├── lifetime_analyzer.hpp
│   │   ├── lifetime_analyzer.cpp
│   │   ├── borrow_checker.hpp
│   │   ├── borrow_checker.cpp
│   │   ├── memory_model.hpp
│   │   └── memory_model.cpp
│   │
│   ├── codegen/                      # Geração de Código
│   │   ├── codegen.hpp
│   │   ├── codegen.cpp
│   │   ├── llvm/                     # Backend LLVM
│   │   │   ├── llvm_codegen.hpp
│   │   │   ├── llvm_codegen.cpp
│   │   │   ├── llvm_module.hpp
│   │   │   ├── llvm_module.cpp
│   │   │   └── llvm_helper.hpp
│   │   ├── jit/                      # Sistema JIT
│   │   │   ├── jit_engine.hpp
│   │   │   ├── jit_engine.cpp
│   │   │   ├── hot_path_detector.hpp
│   │   │   ├── hot_path_detector.cpp
│   │   │   └── profiler.hpp
│   │   │   └── profiler.cpp
│   │   └── optimization/
│   │       ├── optimizer.hpp
│   │       ├── optimizer.cpp
│   │       ├── constant_folding.hpp
│   │       ├── constant_folding.cpp
│   │       ├── dead_code_elimination.hpp
│   │       └── dead_code_elimination.cpp
│   │
│   ├── runtime/                      # Sistema Runtime
│   │   ├── runtime.hpp
│   │   ├── runtime.cpp
│   │   ├── garbage_collector.hpp     # Para casos de fallback
│   │   ├── garbage_collector.cpp
│   │   ├── memory_pool.hpp
│   │   ├── memory_pool.cpp
│   │   └── builtin_functions.hpp
│   │   └── builtin_functions.cpp
│   │
│   ├── utils/                        # Utilitários
│   │   ├── string_utils.hpp
│   │   ├── string_utils.cpp
│   │   ├── file_utils.hpp
│   │   ├── file_utils.cpp
│   │   ├── logger.hpp
│   │   ├── logger.cpp
│   │   ├── config.hpp
│   │   ├── config.cpp
│   │   └── diagnostics.hpp
│   │   └── diagnostics.cpp
│   │
│   └── cli/                          # Interface de Linha de Comando
│       ├── cli.hpp
│       ├── cli.cpp
│       ├── options.hpp
│       └── options.cpp
│
├── include/                          # Headers públicos
│   └── sivert/
│       ├── sivert.hpp
│       ├── api.hpp
│       └── types.hpp
│
├── lib/                              # Bibliotecas estáticas
│   ├── libsivert_core.a
│   └── libsivert_runtime.a
│
├── stdlib/                           # Biblioteca Padrão Sivert
│   ├── core.sv                       # Tipos básicos
│   ├── collections.sv                # Arrays, Maps, etc.
│   ├── io.sv                         # Input/Output
│   ├── math.sv                       # Matemática
│   ├── string.sv                     # Manipulação de strings
│   ├── http.sv                       # Cliente/Servidor HTTP
│   ├── json.sv                       # JSON parsing
│   ├── filesystem.sv                 # Sistema de arquivos
│   └── concurrency.sv                # Programação concorrente
│
├── tests/                            # Testes
│   ├── unit/                         # Testes unitários
│   │   ├── lexer_test.cpp
│   │   ├── parser_test.cpp
│   │   ├── semantic_test.cpp
│   │   ├── memory_test.cpp
│   │   └── codegen_test.cpp
│   ├── integration/                  # Testes de integração
│   │   ├── compiler_test.cpp
│   │   └── runtime_test.cpp
│   └── examples/                     # Programas exemplo
│       ├── hello_world.sv
│       ├── fibonacci.sv
│       ├── web_server.sv
│       ├── data_structures.sv
│       └── memory_management.sv
│
├── tools/                            # Ferramentas auxiliares
│   ├── sivfmt/                       # Formatador de código
│   │   ├── main.cpp
│   │   └── formatter.cpp
│   ├── sivdb/                        # Debugger
│   │   ├── debugger.cpp
│   │   └── debug_info.cpp
│   ├── sivpm/                        # Package manager
│   │   ├── package_manager.cpp
│   │   ├── resolver.cpp
│   │   └── registry.cpp
│   └── grammar_generator/            # Gerador de parser
│       ├── generator.cpp
│       └── lalr_parser.cpp
│
├── docs/                             # Documentação
│   ├── language_spec.md
│   ├── compiler_design.md
│   ├── memory_model.md
│   ├── api_reference.md
│   └── examples/
│
├── benchmarks/                       # Benchmarks de performance
│   ├── compilation_speed/
│   ├── runtime_performance/
│   └── memory_usage/
│
└── scripts/                          # Scripts de build/deploy
    ├── build.sh
    ├── test.sh
    ├── install.sh
    └── package.sh
```

## Principais Arquivos de Código

### 1. Entry Point Principal (src/main.cpp)
```cpp
#include "cli/cli.hpp"
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"
#include "memory/ownership_analyzer.hpp"
#include "codegen/llvm/llvm_codegen.hpp"
#include "utils/logger.hpp"

int main(int argc, char** argv) {
    sivert::CLI cli;
    auto options = cli.parse_arguments(argc, argv);
    
    if (options.show_help) {
        cli.show_help();
        return 0;
    }
    
    sivert::Logger::set_level(options.log_level);
    
    try {
        // Pipeline de compilação
        sivert::Lexer lexer(options.input_file);
        auto tokens = lexer.tokenize();
        
        sivert::Parser parser(tokens);
        auto ast = parser.parse();
        
        sivert::SemanticAnalyzer semantic(ast);
        semantic.analyze();
        
        sivert::OwnershipAnalyzer memory(ast);
        memory.analyze_ownership();
        memory.analyze_lifetimes();
        
        sivert::LLVMCodeGen codegen(ast, options);
        codegen.generate();
        codegen.optimize();
        codegen.emit_object_file(options.output_file);
        
    } catch (const sivert::CompilerException& e) {
        std::cerr << "Erro de compilação: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
```

### 2. Sistema de Tokens (src/lexer/token.hpp)
```cpp
#pragma once
#include <string>
#include <variant>

namespace sivert {

enum class TokenType {
    // Literais
    INTEGER, FLOAT, STRING, CHARACTER, BOOLEAN,
    
    // Identificadores
    IDENTIFIER, KEYWORD,
    
    // Operadores
    PLUS, MINUS, MULTIPLY, DIVIDE, POWER, MODULO,
    ASSIGN, PLUS_ASSIGN, MINUS_ASSIGN,
    EQUAL, NOT_EQUAL, LESS, GREATER, LESS_EQUAL, GREATER_EQUAL,
    LOGICAL_AND, LOGICAL_OR, LOGICAL_NOT,
    NULL_COALESCE, SAFE_NAVIGATION,
    PIPELINE, SPREAD,
    
    // Delimitadores
    LPAREN, RPAREN, LBRACE, RBRACE, LBRACKET, RBRACKET,
    SEMICOLON, COMMA, DOT, COLON, ARROW, FAT_ARROW,
    
    // Palavras-chave
    LET, CONST, VAR, AUTO,
    FUNCTION, DEF, ASYNC, AWAIT,
    CLASS, STRUCT, INTERFACE, ENUM,
    IF, ELIF, ELSE, UNLESS,
    FOR, WHILE, LOOP, MATCH,
    IMPORT, EXPORT, FROM, MODULE,
    TRY, CATCH, FINALLY, THROW,
    RETURN, BREAK, CONTINUE,
    
    // Tipos
    INT, FLOAT_TYPE, STRING_TYPE, BOOL_TYPE, VOID_TYPE,
    
    // Especiais
    NEWLINE, INDENT, DEDENT, EOF_TOKEN
};

struct Position {
    size_t line;
    size_t column;
    size_t offset;
};

using TokenValue = std::variant<
    std::monostate,
    int64_t,
    double,
    std::string,
    char,
    bool
>;

struct Token {
    TokenType type;
    TokenValue value;
    Position position;
    std::string lexeme;
    
    Token(TokenType t, Position pos, std::string lex = "")
        : type(t), position(pos), lexeme(std::move(lex)) {}
};

} // namespace sivert
```

### 3. AST Base (src/parser/ast/ast_node.hpp)
```cpp
#pragma once
#include <memory>
#include <vector>
#include <string>
#include "lexer/token.hpp"

namespace sivert::ast {

enum class NodeType {
    PROGRAM,
    
    // Expressions
    BINARY_OP, UNARY_OP, CALL, MEMBER_ACCESS, INDEX_ACCESS,
    LITERAL, IDENTIFIER, LAMBDA, ARRAY_LITERAL, OBJECT_LITERAL,
    
    // Statements
    EXPRESSION_STMT, VARIABLE_DECL, FUNCTION_DECL, CLASS_DECL,
    IF_STMT, FOR_STMT, WHILE_STMT, MATCH_STMT,
    RETURN_STMT, BREAK_STMT, CONTINUE_STMT,
    
    // Declarations
    IMPORT_DECL, EXPORT_DECL, MODULE_DECL
};

class ASTVisitor;

class ASTNode {
public:
    NodeType type;
    Position position;
    
    explicit ASTNode(NodeType t, Position pos = {}) 
        : type(t), position(pos) {}
    
    virtual ~ASTNode() = default;
    virtual void accept(ASTVisitor& visitor) = 0;
    virtual std::string to_string() const = 0;
};

using ASTNodePtr = std::unique_ptr<ASTNode>;

class Expression : public ASTNode {
public:
    explicit Expression(NodeType t, Position pos = {}) 
        : ASTNode(t, pos) {}
};

class Statement : public ASTNode {
public:
    explicit Statement(NodeType t, Position pos = {}) 
        : ASTNode(t, pos) {}
};

class Declaration : public ASTNode {
public:
    explicit Declaration(NodeType t, Position pos = {}) 
        : ASTNode(t, pos) {}
};

} // namespace sivert::ast
```

### 4. Sistema de Tipos (src/semantic/type_system/type_registry.hpp)
```cpp
#pragma once
#include <unordered_map>
#include <memory>
#include <string>

namespace sivert::types {

enum class TypeKind {
    PRIMITIVE, ARRAY, FUNCTION, CLASS, INTERFACE, ENUM,
    OPTIONAL, GENERIC, TUPLE, UNION
};

class Type {
public:
    TypeKind kind;
    std::string name;
    
    explicit Type(TypeKind k, std::string n) 
        : kind(k), name(std::move(n)) {}
    
    virtual ~Type() = default;
    virtual bool is_compatible_with(const Type& other) const = 0;
    virtual std::string to_string() const { return name; }
};

class PrimitiveType : public Type {
public:
    enum class Primitive {
        INT, FLOAT, DOUBLE, BOOL, CHAR, STRING, VOID
    };
    
    Primitive primitive_type;
    
    PrimitiveType(Primitive p, const std::string& name) 
        : Type(TypeKind::PRIMITIVE, name), primitive_type(p) {}
    
    bool is_compatible_with(const Type& other) const override;
};

class ArrayType : public Type {
public:
    std::shared_ptr<Type> element_type;
    std::optional<size_t> size;
    
    ArrayType(std::shared_ptr<Type> elem, std::optional<size_t> s = std::nullopt)
        : Type(TypeKind::ARRAY, elem->name + "[]"), 
          element_type(elem), size(s) {}
    
    bool is_compatible_with(const Type& other) const override;
};

class TypeRegistry {
private:
    std::unordered_map<std::string, std::shared_ptr<Type>> types;
    
public:
    TypeRegistry();
    
    void register_type(const std::string& name, std::shared_ptr<Type> type);
    std::shared_ptr<Type> get_type(const std::string& name) const;
    std::shared_ptr<Type> create_array_type(std::shared_ptr<Type> element_type);
    std::shared_ptr<Type> create_optional_type(std::shared_ptr<Type> base_type);
    
    // Built-in types
    std::shared_ptr<Type> int_type() const;
    std::shared_ptr<Type> float_type() const;
    std::shared_ptr<Type> string_type() const;
    std::shared_ptr<Type> bool_type() const;
    std::shared_ptr<Type> void_type() const;
};

} // namespace sivert::types
```

### 5. Analisador de Ownership (src/memory/ownership_analyzer.hpp)
```cpp
#pragma once
#include "parser/ast/ast.hpp"
#include "semantic/symbol_table/symbol_table.hpp"
#include <unordered_map>
#include <unordered_set>

namespace sivert::memory {

enum class OwnershipKind {
    OWNED,      // Variável possui o valor
    BORROWED,   // Referência emprestada
    MOVED,      // Valor foi movido
    SHARED      // Referência compartilhada (smart pointer)
};

struct OwnershipInfo {
    OwnershipKind kind;
    std::string owner;  // Nome da variável que possui o valor
    size_t lifetime_id; // ID do lifetime
    bool is_mutable;
};

class OwnershipAnalyzer {
private:
    ast::ASTNodePtr& ast_root;
    SymbolTable& symbol_table;
    
    std::unordered_map<std::string, OwnershipInfo> ownership_map;
    std::unordered_set<std::string> moved_values;
    size_t next_lifetime_id;
    
public:
    explicit OwnershipAnalyzer(ast::ASTNodePtr& ast, SymbolTable& symbols)
        : ast_root(ast), symbol_table(symbols), next_lifetime_id(1) {}
    
    void analyze_ownership();
    void analyze_lifetimes();
    void check_borrowing_rules();
    
    OwnershipInfo get_ownership(const std::string& variable) const;
    bool is_value_moved(const std::string& variable) const;
    
private:
    void visit_assignment(ast::AssignmentNode* node);
    void visit_function_call(ast::CallNode* node);
    void visit_return_statement(ast::ReturnNode* node);
    
    void mark_as_moved(const std::string& variable);
    void transfer_ownership(const std::string& from, const std::string& to);
    size_t create_new_lifetime();
};

} // namespace sivert::memory
```

### 6. Gerador de Código LLVM (src/codegen/llvm/llvm_codegen.hpp)
```cpp
#pragma once
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Value.h>

#include "parser/ast/ast.hpp"
#include "semantic/type_system/type_registry.hpp"
#include "cli/options.hpp"

namespace sivert::codegen {

class LLVMCodeGen {
private:
    llvm::LLVMContext context;
    llvm::IRBuilder<> builder;
    std::unique_ptr<llvm::Module> module;
    
    ast::ASTNodePtr& ast_root;
    const CompilerOptions& options;
    types::TypeRegistry& type_registry;
    
    std::unordered_map<std::string, llvm::Value*> named_values;
    std::unordered_map<std::string, llvm::Function*> functions;
    
public:
    LLVMCodeGen(ast::ASTNodePtr& ast, const CompilerOptions& opts, 
                types::TypeRegistry& types)
        : builder(context), ast_root(ast), options(opts), type_registry(types) {
        module = std::make_unique<llvm::Module>("sivert_module", context);
    }
    
    void generate();
    void optimize();
    void emit_object_file(const std::string& filename);
    void emit_llvm_ir(const std::string& filename);
    
private:
    // Visitors para diferentes tipos de nós
    llvm::Value* visit_expression(ast::Expression* expr);
    llvm::Value* visit_binary_op(ast::BinaryOpNode* node);
    llvm::Value* visit_literal(ast::LiteralNode* node);
    llvm::Value* visit_identifier(ast::IdentifierNode* node);
    llvm::Value* visit_call(ast::CallNode* node);
    
    void visit_statement(ast::Statement* stmt);
    void visit_variable_decl(ast::VariableDeclNode* node);
    void visit_function_decl(ast::FunctionDeclNode* node);
    void visit_if_stmt(ast::IfNode* node);
    void visit_return_stmt(ast::ReturnNode* node);
    
    // Utilitários
    llvm::Type* get_llvm_type(std::shared_ptr<types::Type> type);
    llvm::Function* create_function(const std::string& name, 
                                   llvm::FunctionType* func_type);
    llvm::Value* create_alloca(llvm::Type* type, const std::string& name);
    
    // Gerenciamento de memória
    void generate_memory_management_code(ast::ASTNode* node);
    void insert_destructor_calls();
};

} // namespace sivert::codegen
```

### 7. CMakeLists.txt Principal
```cmake
cmake_minimum_required(VERSION 3.16)
project(Sivert VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

# Include directories
include_directories(${LLVM_INCLUDE_DIRS})
include_directories(src/)
include_directories(include/)

# Compiler definitions
add_definitions(${LLVM_DEFINITIONS})

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -O2")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DNDEBUG")

# Source files
file(GLOB_RECURSE SOURCES "src/*.cpp")
file(GLOB_RECURSE HEADERS "src/*.hpp" "include/*.hpp")

# Create main executable
add_executable(sivert ${SOURCES})

# Link LLVM libraries
llvm_map_components_to_libnames(llvm_libs 
    support core irreader executionengine interpreter
    mcjit object runtimedyld selectiondag x86codegen
)

target_link_libraries(sivert ${llvm_libs})

# Install targets
install(TARGETS sivert DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY stdlib/ DESTINATION lib/sivert/stdlib)

# Tests
enable_testing()
add_subdirectory(tests)

# Tools
add_subdirectory(tools)
```

## Fases de Implementação

### Fase 1: Core Compiler (Meses 1-3)
- [ ] Lexer básico com tokens principais
- [ ] Parser para sintaxe essencial (variáveis, funções, expressões)
- [ ] AST básico
- [ ] Análise semântica inicial
- [ ] Geração de código LLVM simples

### Fase 2: Type System (Meses 4-5)
- [ ] Sistema de tipos completo
- [ ] Inferência de tipos
- [ ] Type checking robusto
- [ ] Generics básicos

### Fase 3: Memory Management (Meses 6-7)
- [ ] Análise de ownership
- [ ] Lifetime analysis
- [ ] Borrow checking
- [ ] Otimizações de memória

### Fase 4: Advanced Features (Meses 8-10)
- [ ] Sistema JIT
- [ ] Async/await
- [ ] Pattern matching
- [ ] Módulos e imports

### Fase 5: Tooling & Stdlib (Meses 11-12)
- [ ] Package manager
- [ ] Debugger
- [ ] Formatador
- [ ] Biblioteca padrão completa

Esta estrutura fornece uma base sólida para implementar o compilador Sivert em C++, com separação clara de responsabilidades e escalabilidade para futuras funcionalidades.



# Linguagem Sivert - Especificação Técnica

## Visão Geral
Sivert é uma linguagem de programação moderna que combina a performance de linguagens compiladas com a expressividade de linguagens dinâmicas, oferecendo gerenciamento automático de memória através de análise estática avançada.

## Características Principais

### Gerenciamento de Memória
- **Sistema de Ownership Inteligente**: Similar ao Rust, mas com inferência automática
- **Análise de Lifetime**: Determinação automática do ciclo de vida das variáveis
- **Contagem de Referência Otimizada**: Para casos onde ownership não é suficiente
- **Pool de Memória**: Alocação em pools para objetos de tamanho similar

### Compilação e Performance
- **Compilação Ahead-of-Time (AOT)** por padrão
- **Just-In-Time (JIT)** para:
  - Código com `@jit` annotation
  - Loops detectados como hot paths
  - Funções polimórficas com tipos frequentes
- **Profile-Guided Optimization (PGO)**
- **LLVM Backend** para otimizações avançadas

## Sintaxe Híbrida - Melhor de Cada Linguagem

### Declaração de Variáveis
```sivert
// Melhor do TypeScript: let/const + inferência + tipos opcionais
let nome = "João"                    // inferido como string
const idade = 25                     // inferido como int, imutável
let dinamico: any = 42              // tipo dinâmico quando necessário
let opcional: string? = null        // nullable types

// Melhor do C++: auto para inferência complexa + referências
auto resultado = calcular_complexo()  // inferência avançada
int& referencia = contador           // referências explícitas
const auto& config = get_config()    // const ref para performance

// Melhor do Python: atribuição simples + múltipla
contador = 0                         // sem declaração para globals/members
x, y, z = get_coordinates()         // unpacking
nome, *resto = lista                // spread operator
```

### Funções
```sivert
// Melhor do TypeScript: function keyword + tipos claros + arrow syntax
function somar(a: int, b: int) -> int {
    return a + b
}

// Melhor do C++: overloading + templates + const
function calcular<T>(a: T, b: T) -> T where T: Numeric {
    return a + b
}

// Melhor do Ruby: def + implicit return + blocks
def processar(dados, &bloco) {
    dados.each |item| bloco(item)  // último valor é retorno automático
}

// Melhor do Python: decorators + default args + kwargs
@cache
def fibonacci(n: int = 1, **options) {
    if n <= 1: return n
    return fibonacci(n-1) + fibonacci(n-2)
}

// Melhor do Lua: local functions + flexible params
local function buscar(tabela, chave, padrao = nil) {
    return tabela[chave] ?? padrao
}

// Lambdas: sintaxe mais limpa combinando o melhor
let quadrado = |x| x * x              // Ruby pipes + implicit return
let filtrar = (lista) => {            // Arrow functions do JS/TS
    lista.filter |x| x > 0
}
```

### Classes e Estruturas
```sivert
// Combinando o melhor: TypeScript constructors + C++ member initialization + Ruby attr
class Pessoa {
    // Melhor do TypeScript: constructor shorthand + access modifiers
    constructor(
        public nome: string,
        private idade: int,
        readonly cpf: string
    ) {}
    
    // Melhor do Ruby: attr_* para getters/setters automáticos
    attr_reader :email
    attr_accessor :telefone
    
    // Melhor do C++: const methods + member initialization lists
    const string get_info() {
        return "\{nome}, \{idade} anos"  // string interpolation
    }
    
    // Melhor do Python: property decorators
    @property
    def eh_adulto() -> bool {
        return self.idade >= 18
    }
    
    // Melhor do Lua: flexible method definitions
    function Pessoa:apresentar() {
        print("Olá, eu sou " .. self.nome)
    }
}

// Melhor do C++: struct para dados + inheritance
struct Ponto3D : public Ponto {
    float z = 0.0f
    
    // Melhor do Ruby: operator overloading syntax
    def +(outro) {
        return Ponto3D(x + outro.x, y + outro.y, z + outro.z)
    }
}

// Melhor combinado: interface/trait system
interface Voador {
    function voar() -> void
    property altitude: float  // property requirements
}

// Melhor do TypeScript: mixins + implements
class Passaro implements Voador, Animal {
    mixin Comunicacao  // Ruby-style mixins
    
    function voar() {
        self.altitude = 100.0
        print("Voando a \{altitude}m")
    }
}
```

### Estruturas de Controle
```sivert
// Melhor combinado: if expressions + pattern matching + guards
if condicao {
    fazer_algo()
} elif outra_condicao && extra_check {  // Python elif + C++ &&
    fazer_outra_coisa()
} else {
    padrao()
}

// Melhor do Ruby: unless + modifier syntax
unless usuario.logado? {
    redirect("/login")
}
fazer_algo() if usuario.admin?  // trailing if

// Melhor pattern matching (Rust + functional)
match valor {
    0 => "zero",
    1..10 => "pequeno",
    x if x > 100 => "grande: \{x}",
    Some(inner) => processar(inner),
    [primeiro, *resto] => "\{primeiro} e mais \{resto.size}",
    _ => "desconhecido"
}

// Melhor dos loops: range syntax + iterators + Ruby blocks
for i in 0..10 {              // Ruby range syntax
    print(i)
}

for i in 0..<lista.size {     // Swift exclusive range
    processo(lista[i])
}

// Melhor do Python: enumerate + zip + comprehensions
for (index, valor) in enumerate(lista) {
    print("\{index}: \{valor}")
}

for (a, b) in zip(lista1, lista2) {
    combinar(a, b)
}

// Melhor comprehensions (Python + functional)
let pares = [x for x in numeros if x % 2 == 0]
let quadrados = numeros.map |x| x * x
let filtrados = numeros.filter |x| x > 5

// Melhor do Lua: flexible for + while
for chave, valor in pairs(tabela) {
    print("\{chave} = \{valor}")
}

while condicao {
    fazer_algo()
    continue if deve_pular()
    break if deve_sair()
}

// Melhor exception handling: try expressions + multiple catch
let resultado = try {
    operacao_perigosa()
} catch IOError as e {
    log.error("IO: \{e}")
    return padrao_io()
} catch ValueError, TypeError as e {  // multiple exception types
    log.error("Valor: \{e}")
    return padrao_valor()
} else {  // Python else clause
    log.info("Sucesso!")
} finally {
    cleanup()
}
```

### Tipos de Dados e Collections
```sivert
// Melhor tipos primitivos: inferência + nullable + range
let verdadeiro = true           // bool inferido
let numero = 42                 // int inferido  
let decimal = 3.14              // float inferido
let texto = "Olá mundo"         // string inferido
let opcional: string? = null    // TypeScript nullable

// Melhor arrays: literal syntax + type inference + slicing
let numeros = [1, 2, 3, 4, 5]          // array literal
let nomes: string[] = []               // typed empty array
let slice = numeros[1:3]               // Python slicing
let ultimo = numeros[-1]               // negative indexing
let copia = [...numeros, 6, 7]         // spread operator

// Melhor maps/dicts: Ruby hash + TS object syntax
let config = {
    "host": "localhost",
    "port": 8080,
    timeout: 5000,                     // key without quotes
    ssl: true
}

// Melhor do Lua: table flexibility + metatables
let tabela = {
    nome = "João",
    idade = 30,
    [dinamica] = "valor dinâmico",     // computed keys
    funcao = |x| x * 2                // function values
}

// Melhor records/structs: named tuples + destructuring
let ponto = (x: 10, y: 20)           // named tuple
let (x, y) = ponto                   // destructuring
let pessoa = { nome: "Ana", idade: 25 }
let { nome, idade } = pessoa         // object destructuring

// Melhor enums: C++ scoped + Rust pattern matching
enum Status {
    Pendente,
    Processando(progresso: float),
    Concluido { resultado: string },
    Erro(codigo: int, mensagem: string)
}

let status = Status.Processando(0.75)
match status {
    .Pendente => "Aguardando...",
    .Processando(p) if p > 0.5 => "Quase pronto!",
    .Concluido { resultado } => "Feito: \{resultado}",
    _ => "Outro status"
}

// Melhor generics: TypeScript constraints + C++ concepts
function processar<T>(dados: T[]) -> T[] where T: Comparable + Display {
    return dados.sort().take(10)
}

// Melhor ranges: Ruby + Swift syntax
let range1 = 0..10      // inclusive range
let range2 = 0..<10     // exclusive range  
let step = 0..100:2     // step range
let chars = 'a'..'z'    // character range
```

### Strings e Interpolação
```sivert
// Melhor string interpolation: várias sintaxes suportadas
let nome = "Maria"
let idade = 25

// Ruby style (preferida)
let msg1 = "Olá \{nome}, você tem \{idade} anos"

// Python f-string style  
let msg2 = f"Olá {nome}, você tem {idade} anos"

// Template literals (JS/TS)
let msg3 = `Olá ${nome}, você tem ${idade} anos`

// Melhor strings: raw + multiline + heredoc
let raw = r"C:\Users\nome\file.txt"        // raw string
let multiline = """
    Esta é uma string
    multiline com indentação
    automática removida
"""

let heredoc = <<EOF
    Texto longo com formatação
    preservada exatamente como
    escrito aqui
EOF

// Melhor regex: literal syntax + named groups
let pattern = /(\d{4})-(\d{2})-(\d{2})/    // literal regex
let date_pattern = /(?<ano>\d{4})-(?<mes>\d{2})-(?<dia>\d{2})/
```
### Módulos e Imports
```sivert
// Melhor imports: ES6 + Python + clear exports
import { funcao1, funcao2 } from "modulo"           // named imports
import * as Utils from "utils"                      // namespace import
import "config" as cfg                               // aliased import
import http                                          // simple import

// Python-style from imports
from collections import { HashMap, ArrayList }
from math import sin, cos, pi

// Melhor exports: clear and flexible
export function publica() { }                       // named export
export const CONSTANTE = 42                         // const export
export default class MinhaClasse { }                // default export
export { privada as publica_alias }                 // aliased export

// Module definition (melhor do Lua + TypeScript)
module MeuModulo {
    local function helper() { }                     // private function
    
    export function api() {                         // public function
        return helper()
    }
    
    export const VERSION = "1.0.0"
}

// Conditional imports (melhor do C++ + modern features)
#if DEBUG
import "debug_tools"
#endif

import http from "node:http" if platform == "node"  // conditional
```

### Annotations e Metadados
```sivert
// Melhor decorators: Python style + TypeScript + attributes
@cache                           // simple decorator
@deprecated("Use nova_funcao() instead")
@jit(threshold: 1000)           // decorator with parameters
function calculo_intensivo(dados: int[]) -> int {
    // código
}

// Melhor attributes: C# + Rust style
#[inline]                       // Rust-style attribute
#[no_mangle]
#[thread_safe(level: "strict")]
function operacao_critica() { }

// Melhor compile-time: constexpr + macros + meta
@const_eval                     // evaluated at compile time  
function fibonacci_ct(n: int) -> int {
    return n <= 1 ? n : fibonacci_ct(n-1) + fibonacci_ct(n-2)
}

// Melhor meta-programming: templates + reflection
@reflect                        // enable reflection
class Serializavel {
    @json_field("user_name")     // field mapping
    nome: string
    
    @json_ignore
    senha: string
}

// Conditional compilation (melhor do C++ + Rust)
#[cfg(feature = "web")]
function handle_http() { }

#[cfg(debug_assertions)]
function debug_info() { }

// Testing attributes (melhor do Rust + Python)
#[test]
function test_soma() {
    assert_eq(somar(2, 3), 5)
}

#[benchmark]
function bench_algoritmo(b: &mut Bencher) {
    b.iter(|| algoritmo_complexo())
}
```

### Programação Funcional
```sivert
// Melhor closures: capture syntax + lifetime management
let multiplicador = 5
let closure = |x| {
    x * multiplicador     // automatic capture by reference
}

let owned_closure = move |x| {    // explicit move semantics  
    x * multiplicador
}

// Melhor higher-order functions: chainable + readable
let numeros = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
let resultado = numeros
    .filter |x| x % 2 == 0        // Ruby block syntax
    .map |x| x * x                // chainable operations
    .reduce(0) |acc, x| acc + x   // with initial value

// Melhor async/await: simple + powerful
async function buscar_dados(url: string) -> Result<Data, Error> {
    let response = await http.get(url)
    let data = await response.json()
    return Ok(data)
}

// Melhor error handling: Result types + ? operator
function dividir(a: float, b: float) -> Result<float, string> {
    if b == 0.0 {
        return Err("Divisão por zero")
    }
    return Ok(a / b)
}

let resultado = dividir(10.0, 2.0)?  // early return on error
```

### Sistema de Ownership
```sivert
// Ownership automático
function processar_dados() {
    let dados = criar_array(1000);  // 'dados' é owner
    processar(dados);               // ownership transferido
    // 'dados' é automaticamente limpo
}

// Borrowing explícito quando necessário
function ler_dados(dados: &int[]) {  // borrowed reference
    for item in dados {
        println(item);
    }
    // não limpa 'dados'
}

// Smart pointers para casos complexos
shared_ptr<Objeto> compartilhado = make_shared<Objeto>();
weak_ptr<Objeto> fraco = compartilhado.weak();
```

### Análise de Lifetime
```sivert
// Lifetimes inferidos automaticamente
function criar_e_usar() {
    let objeto = Objeto();          // lifetime: função inteira
    let referencia = &objeto;       // lifetime: até fim do objeto
    usar(referencia);
    // objeto é limpo automaticamente aqui
}

// Lifetimes explícitos quando necessário
function complexo<'a>(dados: &'a int[]) -> &'a int {
    // retorna referência com mesmo lifetime dos dados
}
```

## Sistema de Compilação

### Compilador Sivert (sivc)
```bash
# Compilação básica
sivc programa.sv -o programa

# Com otimizações
sivc programa.sv -O2 -o programa

# Com JIT habilitado
sivc programa.sv --jit -o programa

# Profile-guided optimization
sivc programa.sv --pgo-generate -o programa_profile
./programa_profile  # executa e gera dados de profiling
sivc programa.sv --pgo-use -o programa_otimizado
```

### Build System (siv.toml)
```toml
[project]
name = "meu_projeto"
version = "1.0.0"
authors = ["Seu Nome <email@exemplo.com>"]

[dependencies]
http_client = "2.1.0"
json = "1.0.0"

[build]
optimization_level = 2
jit_enabled = true
target = "x86_64-linux-gnu"

[memory]
default_pool_size = "64MB"
enable_ownership_analysis = true
gc_fallback = false  # não usar GC como fallback
```

## Ferramentas do Ecossistema

### Package Manager (sivpm)
```bash
# Instalar dependência
sivpm install http_client

# Criar projeto
sivpm new meu_projeto --template=web

# Executar testes
sivpm test

# Build e publicar
sivpm build --release
sivpm publish
```

### REPL e Debug
```bash
# REPL interativo com JIT
sivert

# Debugger integrado
sivdb programa --break-on="linha:42"
```

## Exemplo Completo - Web Server Moderno
```sivert
// arquivo: web_server.sv
import { Server, Request, Response, Router } from "http"
import { json, toml } from "serialization" 
import { Database } from "database"

// Configuration with TOML support
let config = toml.load("config.toml")

// Modern class with best syntax features
@jit                           // JIT optimization for hot paths
class WebServer {
    private server: Server
    private db: Database
    private routes: Router
    
    // TypeScript-style constructor with parameter properties
    constructor(
        private port: int = 8080,
        private host: string = "localhost"  
    ) {
        self.server = Server.new(host, port)
        self.db = Database.connect(config.database_url)
        self.routes = Router.new()
        self.setup_routes()
    }
    
    // Ruby-style method with implicit return
    def setup_routes() {
        // Modern route definition with closures
        routes.get("/api/users") |req| -> {
            let users = db.users.find_all()
            Response.json(users)
        }
        
        routes.post("/api/users") |req| -> {
            let user_data = req.json()?  // error propagation
            let user = User.create(user_data)
            
            match db.users.save(user) {
                Ok(saved) => Response.created(saved),
                Err(e) => Response.bad_request(f"Error: {e}")
            }
        }
        
        // Pattern matching in routes
        routes.get("/api/users/:id") |req| -> {
            let id = req.params["id"].parse::<int>()?
            
            match db.users.find(id) {
                Some(user) => Response.json(user),
                None => Response.not_found("User not found")
            }
        }
    }
    
    // Async method with error handling
    async def start() -> Result<(), ServerError> {
        println("🚀 Servidor iniciando em http://\{host}:\{port}")
        
        // Middleware chain (functional style)
        let app = server
            .use(cors_middleware())
            .use(json_parser())
            .use(auth_middleware())
            .use(routes)
        
        app.listen().await?
        println("✅ Servidor rodando!")
        
        Ok(())
    }
    
    // Graceful shutdown
    async def shutdown() {
        println("🛑 Desligando servidor...")
        db.close().await
        server.close().await
        println("👋 Servidor desligado")
    }
}

// Modern user model with attributes
#[derive(Serialize, Deserialize)]  
@table("users")
struct User {
    @primary_key
    id: int?,
    
    @required
    @length(min: 2, max: 50)
    nome: string,
    
    @email
    @unique  
    email: string,
    
    @default(|| DateTime.now())
    criado_em: DateTime,
    
    // Computed property
    @computed
    def nome_completo() -> string {
        "\{nome} <\{email}>"
    }
}

// Main function with error handling
async def main() -> Result<(), Box<Error>> {
    let server = WebServer(port: 3000, host: "0.0.0.0")
    
    // Setup signal handlers for graceful shutdown
    signal.on("SIGTERM") || -> {
        server.shutdown().await
        exit(0)
    }
    
    // Start server with error handling
    try {
        server.start().await?
    } catch ServerError as e {
        eprintln("❌ Erro no servidor: \{e}")
        return Err(e.into())
    }
    
    Ok(())
}

// Entry point
if __name__ == "__main__" {
    match main().await {
        Ok(_) => exit(0),
        Err(e) => {
            eprintln("💥 Falha fatal: \{e}")
            exit(1)
        }
    }
}
```

## Vantagens da Linguagem Sivert

1. **Zero-cost abstractions**: Performance próxima ao C++ com sintaxe expressiva
2. **Memory safety**: Sem vazamentos ou acessos inválidos, sem GC
3. **Flexibilidade sintática**: Desenvolvedores podem usar o estilo que preferirem
4. **JIT inteligente**: Otimização automática de hot paths
5. **Ecossistema moderno**: Ferramentas integradas para desenvolvimento
6. **Interoperabilidade**: FFI simples com C/C++/Rust
7. **Compile-time garantees**: Muitos erros detectados na compilação

A linguagem Sivert oferece o melhor dos mundos: a performance de linguagens sistemas com a produtividade de linguagens de alto nível, tudo isso mantendo segurança de memória sem overhead de runtime.

---
## Processo de Release

Uma release segue o fluxo descrito abaixo. A gate principal é a suíte de
testes do repositório rodando de ponta a ponta no Linux (`ctest`), porque a
geração de executáveis depende de LLVM 21 (linkado em `sivert_core`).

1. **Versão**
   - `CMakeLists.txt`: `SIVERT_VERSION_MAJOR/MINOR/PATCH` e
     `SIVERT_VERSION_STRING` (consumidos por `configure_file` em
     `include/sivert/version.hpp.in`).
   - `ROADMAP.md` (badge de versão) e `PROJETO.md` em PT-BR espelham o mesmo
     número.

2. **Gate de qualidade (obrigatório antes do tag)**
   - Build completo no Linux (`LLVM-21.1.0-Linux-X64`): compilador,
     `sivert_tests`, `build-examples` (todos os exemplos = executáveis
     corretos e relocáveis) e as ferramentas (`sivlsp`, `sivfmt`, `sivpm`,
     `sivdb`).
   - `ctest --output-on-failure`: as suítes (unit, integração, cross-platform,
     exemplos de frontend, fuzz mínimo de robustez) passam; não deve haver
     crash/hang no fuzz.
   - Sanity check: `hello_world.sv`, `fibonacci.sv`, `ownership.sv`, `primes.sv`
     compilando para executáveis que rodam e retornam 0.

3. **CHANGELOG.md**
   - Mantido em formato "Keep a Changelog": seção `[Unreleased]` migrada para
     a versão acompanhada da data de corte.

4. **Tag e release**
   - `git tag vX.Y.Z` + `git push --tags`.
   - `.github/workflows/release.yml` (trigger em tags) roda o matrix build e
     cria o GitHub Release com artefatos por plataforma via
     `softprops/action-gh-release`.
   - A release só é criada depois que o build + testes do tag passam no CI.

5. **Pós-release**
   - Nova seção `[Unreleased]` no `CHANGELOG.md`; versão de dev continua em
     `SIVERT_VERSION_STRING`.
