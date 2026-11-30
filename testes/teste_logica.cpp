// =============================================================================
//  Teste local da lógica do desafio (roda no PC, sem placa).
//
//  Compilar e rodar, a partir da raiz do repositório: veja testes/README.md.
// =============================================================================
#include <cassert>
#include <cstdio>
#include <cstring>

#include "Desafio.h"
#include "Elementos.h"

static void testarSenhaFixa() {
  char senha[config::TAMANHO_SENHA + 1];

  const uint8_t exemploReadme[] = {10, 6, 5};  // Ne C B
  calcularSenha(exemploReadme, 3, senha);
  assert(strcmp(senha, "1065") == 0);

  const uint8_t umDigito[] = {1, 2, 3, 4};  // H He Li Be
  calcularSenha(umDigito, 4, senha);
  assert(strcmp(senha, "1234") == 0);

  const uint8_t doisDigitos[] = {99, 20};  // Es Ca
  calcularSenha(doisDigitos, 2, senha);
  assert(strcmp(senha, "9920") == 0);
  puts("ok  senha calculada a partir dos elementos");
}

static void testarSimbolos() {
  assert(strcmp(elementos::simbolo(1), "H") == 0);
  assert(strcmp(elementos::simbolo(10), "Ne") == 0);
  assert(strcmp(elementos::simbolo(20), "Ca") == 0);
  assert(strcmp(elementos::simbolo(99), "Es") == 0);
  assert(strcmp(elementos::simbolo(0), "?") == 0);    // fora do intervalo
  assert(strcmp(elementos::simbolo(100), "?") == 0);
  puts("ok  simbolos da tabela periodica");
}

// Sorteia muitos desafios em cada nível de dificuldade e confere as regras
static void testarSorteio() {
  const uint8_t limites[] = {20, 40, 60, 80, 99};  // nível 1 a 5 (Config.h)
  for (uint8_t limite : limites) {
    for (int i = 0; i < 5000; i++) {
      const Desafio d = gerarDesafio(limite);

      assert(strlen(d.senha) == config::TAMANHO_SENHA);
      assert(d.quantidadeElementos >= 2 && d.quantidadeElementos <= config::TAMANHO_SENHA);

      for (uint8_t e = 0; e < d.quantidadeElementos; e++) {
        assert(d.numerosAtomicos[e] >= 1 && d.numerosAtomicos[e] <= limite);
        assert(strcmp(elementos::simbolo(d.numerosAtomicos[e]), "?") != 0);
      }

      char conferida[config::TAMANHO_SENHA + 1];
      calcularSenha(d.numerosAtomicos, d.quantidadeElementos, conferida);
      assert(strcmp(conferida, d.senha) == 0);
    }
  }
  puts("ok  sorteio: 4 digitos, elementos dentro do limite de cada nivel");
}

int main() {
  testarSenhaFixa();
  testarSimbolos();
  testarSorteio();
  puts("TODOS OS TESTES PASSARAM");
  return 0;
}
