# Sivert Roadmap

<div align="center">

**Roteiro de desenvolvimento do Sivert rumo à versão 1.0**

[![Version](https://img.shields.io/badge/version-0.1.0-blue.svg)](https://github.com/sivert-lang/sivert/releases)
[![Status](https://img.shields.io/badge/status-active_development-orange.svg)](https://github.com/sivert-lang/sivert)

</div>

## Resumo

O núcleo do compilador Sivert é real e substancial: pipeline frontend → semântica → memória → codegen LLVM 21 funcional (~37.000 linhas de C++23), que já compila os exemplos do repositório. Porém, a história de release round-trip **não está pronta para 1.0** — há bugs de crash/hang no parser, a superfície de memory safety over-promise (GC/refcount/borrow runtime não existem no código gerado), o codegen ignora silenciosamente vários nós, e o ecossistema (tools/docs/CI/tests) está majoritariamente como esqueleto aspiracional.

Este roadmap organiza o trabalho em **4 fases** progressivas.

---

## Visão Geral das Fases

| Fase | Foco | Objetivo |
|------|------|----------|
| **Fase 1** | Corretude do core | Eliminar crashes, hangs e bugs semânticos do frontend |
| **Fase 2** | Memory safety honesta | Implementar tracking real OU documentar limites honestamente |
| **Fase 3** | Codegen confiável | Gerar executáveis corretos e completos via LLVM |
| **Fase 4** | Release engineering | Empacotar, documentar e publicar a versão 1.0 |

---

## Fase 1 — Corretude do Core

> **Prioridade máxima.** Sem isso, o compilador pode travar ou crashar com entrada inválida.

- [ ] **Fix: loop infinito no parser `trait`/`impl`**
  - `parse_trait_declaration` (parser.cpp:1929) e `parse_impl_declaration` (1981) não têm garantia de progresso — token inválido no corpo trava o `while`. Adicionar guarda de no-progress (padrão de `parse_block_statement`).

- [ ] **Fix: recursão sem guarda (stack overflow)**
  - `parse_assignment`, `parse_ternary`, `parse_unary`, `parse_primary_type` recorrem no stack nativo sem passar por `enter_recursion()`. Roteá-los por `enter_recursion` ou limitar o encadeamento de operadores.

- [ ] **Fix: crash em token `INVALID` (`std::bad_variant_access`)**
  - `consume()` retorna token com `value = std::monostate`; callers fazem `std::get<std::string>` e lançam exceção. Adicionar acesso seguro ao valor do token.

- [ ] **Fix: cache da symbol table obsoleto**
  - `SymbolTable::lookup_cache_` nunca é invalidado quando scopes mudam. Invalidar o cache em `push_scope`/`pop_scope`.

- [ ] **Fix: tipos de scope**
  - `SymbolTable::push_scope()` sempre cria tipo `BLOCK`, quebrando `find_function_scope()`/`find_class_scope()`. Suportar escopos `FUNCTION`/`CLASS`.

- [ ] **Enforce `const`**
  - Nada impede atribuição a variável `const`. Adicionar checagem de mutabilidade em `AssignmentNode`.

- [ ] **Deteção de inicialização-antes-de-uso**
  - `let x: int; print(x)` compila hoje. Adicionar análise de uso antes de atribuição/declaração.

- [ ] **Decidir destino do código `#if 0`**
  - Blocos desabilitados (parser.cpp:1811, 2156, 2274, 2664, 3332, 3490) contêm features documentadas: destructuring, async/await, decorators, result types, try-operator `?`, null-coalesce, guard/range patterns. Implementar ou remover de docs.

- [ ] **Remover stubs enganosos**
  - Bloco Send/unsafe (borrow_checker.cpp:614-1238) e helpers de trait que retornam `false` fixo. Ou implementar, ou remover.

---

## Fase 2 — Memory Safety Honesta

> **Maior risco de reputação.** As claims atuais (GC, refcount, borrow runtime) não correspondem ao código gerado.

- [ ] **Rastrear moves via chamada de função**
  - `consume(x); consume(x)` passa hoje. Marcar ownership de parâmetros por valor.

- [ ] **Expandir registro de borrows além de `&ident`**
  - `&vec[0]`, `&obj.field`, reborrows não são rastreados (`extract_borrowed_variable` só trata `&Ident`, borrow_checker.cpp:401). Modelar borrows via indexação/campos.

- [ ] **Decidir: enforcement em runtime OU compile-time-only**
  - Codegen não baixa o modelo de memória (`generate_memory_management` é stub). Ou implementar enforcement real, ou documentar honestamente e desligar claims de GC/refcount runtime.

- [ ] **Ativar/limpar tipos de violation**
  - Dos 21 `MemoryViolationKind` declarados, ~9 são emitidos em código alcançável; vários vêm de rotinas mortas. Alinhar com o que é realmente detectado.

- [ ] **Corrigir copy vs move por traits de tipo**
  - Hoje é lista hardcoded de nomes (`{"int","float","bool","char","i32","f64"}`). Usar traits de tipo reais.

- [ ] **Fix vazamentos do memory pool**
  - `allocate_new_block` aloca blocos nunca liberados (destructor só libera `pool_start_`), e `owns()` quebra ao reassinar `pool_end_`.

- [ ] **Fix underflow em `merge_free_blocks`**
  - Loop `i < blocks_.size() - 1` underflowa a `SIZE_MAX` se `blocks_` estiver vazio.

- [ ] **Remover reference counting morto**
  - `reference_counting.cpp` não tem caller algum. Remover ou integrar.

---

## Fase 3 — Codegen Confiável

> **Gerar executáveis corretos e completos via LLVM.**

- [ ] **Lowerar ou rejeitar nós ignorados silenciosamente**
  - Statements `default: break;` (llvm_codegen.cpp:412) ignoram `match`, `try/catch`, `throw`, `loop`, destructuring. Expressions sem handler: ternary, lambda, null literal, regex. Ou lowizar, ou emitir erro claro.

- [ ] **Implementar operadores faltantes**
  - Binários: power, bitwise, shifts, `is/as/in`. Unários: `+`, `sizeof`, `await`, e os de memória `move`/`borrow`/`dereference` (não baixam nada).

- [ ] **Fix geração de classes**
  - Métodos são stubs vazios e campos todos `i32` fixo (llvm_codegen.cpp:656-711). Gerar corpos de método, `this`, e tipos reais de campo.

- [ ] **Fix name mangling**
  - Métodos usam `Name::method` com `::`, que não é símbolo C válido e não linka com linker real. Adotar mangling válido.

- [ ] **Fix `create_load` fallback a `i32`**
  - Com ponteiros opacos (LLVM 21), load mal-typed corrompe dados silenciosamente. Usar tipo real do pointee.

- [ ] **Fix shadowing de variáveis entre blocos**
  - `named_values_` não é salvo/restaurado entre blocos; variáveis internas sobrescrevem as externas.

- [ ] **Fix array literal com side-effects**
  - Elementos são regenerados duas vezes (llvm_codegen.cpp:2483), duplicando efeitos colaterais.

- [ ] **Ativar passes custom ou removê-los**
  - `constant_folding.cpp`/`dead_code_elimination.cpp`/`optimizer.cpp` são dead code — nunca instanciados. Colar no pipeline NPM ou remover.

- [ ] **Remover `get_assert_function`**
  - Declarado em `llvm_codegen.hpp` mas nunca definido.

- [ ] **Fix buttess de linkagem**
  - Dangling `const char*` no vetor LLD (main.cpp:270-273, buffer reserva 96). Descobrir runtime archive de forma determinística (hoje só se estiver perto do cwd).

- [ ] **Fix JIT**
  - `get_function<int (*)()>` hardcoda assinatura; `opt_level_` ignorado (fixo O2); resolver símbolos `sivert_*` do processo hospedeiro.

---

## Fase 4 — Release Engineering

> **Empacotar, documentar e publicar a versão 1.0.**

- [ ] **Binário relocável**
  - Hoje depende de `libc++.so` e LLVM em caminhos `/tmp`. Linkar libc++ estaticamente ou bundlar LLVM (necessário para `brew install`/`winget` significarem algo).

- [ ] **Wire tools no build**
  - `tools/CMakeLists.txt` desabilita explicitamente `sivfmt`/`sivlsp`/`sivpm`/`sivdb` ("Tool files are not yet implemented"). Wire-las de verdade ou removê-las mais suas menções em docs.

- [ ] **Registrar todos os testes no CMake**
  - `tests/CMakeLists.txt` não compila `memory_safety_comprehensive_test`, `type_system_advanced_test`, `end_to_end_compilation_test`, `platform_tests`.

- [ ] **Reescrever/remover testes impossíveis**
  - Testes do borrow checker esperam `PARTIAL_MOVE`, `DATA_RACE_POTENTIAL`, `SEND_ERROR` que nunca são emitidos — não podem passar.

- [ ] **Alinhar CI com a realidade**
  - `production-ci.yml` referencia `scripts/check-license-headers.py` e `rust-target`/Cargo inexistentes. Remover `actions/create-release@v1` deprecado.

- [ ] **Alinhar docs com o que shippa**
  - USER_GUIDE/API_REFERENCE descrevem produtos inexistentes: `sivpm init`, `brew install sivert`, `winget install Sivert.Sivert`, LSP v3.17, package manager CLI. Remover ou implementar.

- [ ] **Corrigir versionamento**
  - `sivert.hpp:6` hardcoda `"0.1.0"` em vez de usar `version.hpp` gerado. `build/include/sivert/version.hpp` commitado tem placeholders `@VAR@` não expandidos.

- [ ] **Adicionar `CHANGELOG.md`**
  - Referenciado por scripts mas inexistente.

- [ ] **Bump de versão → 1.0.0**
  - Com tags de release e notas.

- [ ] **Melhorar erros: contexto de fonte e limite**
  - Erros com caret apontando a coluna (Sugestão: `--> file.sv` com linha de código) e limite de erros para evitar flood.

---

## Critérios de Saída (Definition of Done) para 1.0

Uma release **1.0** só é defensável quando:

- [ ] Nenhum input válido causa crash ou hang do compilador (fuzz mínimo)
- [ ] `hello_world.sv`, `fibonacci.sv`, `ownership.sv` produzem executáveis corretos e relocáveis
- [ ] Claims de memory safety correspondem ao que o código gerado realmente faz
- [ ] Todos os nós AST que o parser constrói são lowerados pelo codegen (ou rejeitados com erro claro)
- [ ] Ferramentas (ou suas menções em docs) estão alinhadas com a realidade
- [ ] Suíte de testes completa passa e está registrada no CMake
- [ ] `CHANGELOG.md`, versão `1.0.0` e processo de release documentado
- [ ] Docs não descrevem produtos/builds inexistentes

---

## Licença

Sivert é licenciado sob a [MIT License](LICENSE).
