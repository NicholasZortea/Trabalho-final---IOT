#include "Tela.h"

#include <SPI.h>
#include <Adafruit_GFX.h>
#include "Config.h"
#include "Elementos.h"

namespace tela {

namespace {

constexpr uint16_t LARGURA = 240;
constexpr uint16_t ALTURA  = 135;
constexpr uint16_t MARGEM  = 6;

constexpr uint16_t Y_PLACAR   = 4;
constexpr uint16_t Y_DICAS    = 30;
constexpr uint16_t Y_MENSAGEM = 62;
constexpr uint16_t Y_ENTRADA  = 86;
constexpr uint16_t Y_RODAPE   = 124;
constexpr uint16_t Y_PAINEL_DICA = 72;  // abaixo do detalhe de aviso()

constexpr uint8_t LARGURA_CARACTERE = 6;  // fonte padrão no tamanho 1
constexpr uint8_t ALTURA_CARACTERE  = 8;

constexpr uint16_t X_VIDAS       = 80;
constexpr uint16_t RAIO_VIDA     = 6;
constexpr uint16_t ESPACO_VIDAS  = 18;
constexpr uint16_t X_TEMPO       = 180;
constexpr uint16_t ALERTA_TEMPO_S = 10;

constexpr uint16_t COR_TEXTO     = ST77XX_WHITE;
constexpr uint16_t COR_VIDA      = ST77XX_RED;
constexpr uint16_t COR_VIDA_VAZIA = 0x4208;  // cinza

Adafruit_ST7789 tft(config::PINO_TFT_CS, config::PINO_TFT_DC, config::PINO_TFT_RST);
uint16_t corFundoAtual = COR_NORMAL;

void limpar(uint16_t corFundo) {
  corFundoAtual = corFundo;
  tft.fillScreen(corFundo);
  tft.setTextColor(COR_TEXTO, corFundo);
}

void escrever(uint16_t x, uint16_t y, uint8_t tamanho, const char* texto) {
  tft.setTextSize(tamanho);
  tft.setCursor(x, y);
  tft.print(texto);
}

void desenharVidas(uint8_t vidas) {
  for (uint8_t i = 0; i < config::VIDAS_INICIAIS; i++) {
    const uint16_t cor = (i < vidas) ? COR_VIDA : COR_VIDA_VAZIA;
    tft.fillCircle(X_VIDAS + i * ESPACO_VIDAS, Y_PLACAR + RAIO_VIDA + 1, RAIO_VIDA, cor);
  }
}

void desenharPlacar(const Placar& placar) {
  char texto[8];
  snprintf(texto, sizeof(texto), "Nv%u", (unsigned)placar.nivel);
  escrever(MARGEM, Y_PLACAR, 2, texto);
  desenharVidas(placar.vidas);
  tempo(placar.segundosRestantes);
}

void desenharDicas(const Desafio& desafio) {
  tft.setTextSize(3);
  tft.setCursor(MARGEM, Y_DICAS);
  for (uint8_t i = 0; i < desafio.quantidadeElementos; i++) {
    tft.print(elementos::simbolo(desafio.numerosAtomicos[i]));
    tft.print(' ');
  }
}

// Escreve no tamanho 1 quebrando em linhas (de preferência nos espaços).
void escreverQuebrado(uint16_t y, const char* texto, uint8_t maxLinhas) {
  constexpr size_t POR_LINHA = (LARGURA - 2 * MARGEM) / LARGURA_CARACTERE;
  char linha[POR_LINHA + 1];
  for (uint8_t l = 0; l < maxLinhas && *texto; l++) {
    size_t n = strlen(texto);
    if (n > POR_LINHA) {
      size_t corte = POR_LINHA;
      while (corte > 0 && texto[corte] != ' ') corte--;
      n = corte > 0 ? corte : POR_LINHA;  // palavra maior que a linha: corta
    }
    memcpy(linha, texto, n);
    linha[n] = '\0';
    escrever(MARGEM, y + l * (ALTURA_CARACTERE + 2), 1, linha);
    texto += n;
    while (*texto == ' ') texto++;
  }
}

// Dica do Grupo 5 (canhão/radar): "R1|<id><E|A><xx><yy>|...", com x e y em %
// (00-99) do quadrado que envolve o radar deles; E = inimigo, A = aliado.
// Desenha um radar pequeno à direita do painel. false se o formato não bate.
bool desenharRadarG5(uint16_t yTexto, const char* conteudo) {
  if (strncmp(conteudo, "R1", 2) != 0 || (conteudo[2] != '|' && conteudo[2] != '\0')) {
    return false;
  }
  constexpr int16_t R  = 22;
  constexpr int16_t CX = LARGURA - MARGEM - R;
  constexpr int16_t CY = Y_PAINEL_DICA + 2 + R;
  constexpr uint16_t COR_GRADE = 0x7BEF;  // cinza
  tft.drawFastHLine(CX - R, CY, 2 * R + 1, COR_GRADE);
  tft.drawFastVLine(CX, CY - R, 2 * R + 1, COR_GRADE);
  tft.drawCircle(CX, CY, R, COR_TEXTO);

  for (const char* p = conteudo; (p = strchr(p, '|')) != nullptr;) {
    const char* q = ++p;
    while (isdigit((unsigned char)*q)) q++;  // id do alvo (1 ou 2 dígitos)
    if (q == p || (*q != 'E' && *q != 'A')) continue;
    const bool inimigo = *q++ == 'E';
    if (!isdigit((unsigned char)q[0]) || !isdigit((unsigned char)q[1]) ||
        !isdigit((unsigned char)q[2]) || !isdigit((unsigned char)q[3]) ||
        (q[4] != '|' && q[4] != '\0')) continue;
    const int16_t x = CX - R + ((q[0] - '0') * 10 + (q[1] - '0')) * 2 * R / 99;
    const int16_t y = CY - R + ((q[2] - '0') * 10 + (q[3] - '0')) * 2 * R / 99;
    if (inimigo) tft.drawCircle(x, y, 2, ST77XX_RED);
    else         tft.fillCircle(x, y, 2, ST77XX_CYAN);
  }

  escrever(MARGEM, yTexto, 1, "Radar do canhao:");
  tft.setTextColor(ST77XX_RED, corFundoAtual);
  escrever(MARGEM, yTexto + 12, 1, "o inimigo");
  tft.setTextColor(ST77XX_CYAN, corFundoAtual);
  escrever(MARGEM, yTexto + 24, 1, "* aliado");
  tft.setTextColor(COR_TEXTO, corFundoAtual);
  return true;
}

void desenharRodape(uint32_t pontos) {
  char texto[24];
  snprintf(texto, sizeof(texto), "Pontos: %lu", (unsigned long)pontos);
  escrever(MARGEM, Y_RODAPE, 1, texto);
}

}  // namespace

void iniciar() {
  pinMode(config::PINO_TFT_BL, OUTPUT);
  digitalWrite(config::PINO_TFT_BL, HIGH);  // liga a luz de fundo

  // Pinos SPI do T-Display precisam ser definidos antes do init
  SPI.begin(config::PINO_TFT_SCLK, -1, config::PINO_TFT_MOSI, config::PINO_TFT_CS);
  tft.init(ALTURA, LARGURA);
  tft.setRotation(1);  // horizontal: 240x135
}

void menu(uint32_t recorde) {
  limpar(COR_NORMAL);
  escrever(MARGEM, 6, 3, "SENHA");
  escrever(MARGEM, 34, 3, "QUIMICA");

  escrever(MARGEM, 70, 1, "Senha = numeros atomicos em ordem");
  escrever(MARGEM, 82, 1, "Ex: Ne C B -> 1065");
  escrever(MARGEM, 94, 1, "* limpa   D apaga   A dica");

  char texto[24];
  snprintf(texto, sizeof(texto), "Recorde: %lu", (unsigned long)recorde);
  escrever(MARGEM, 110, 1, texto);
  escrever(MARGEM, Y_RODAPE, 1, "Aperte # para jogar");
}

void rodada(const Desafio& desafio, const Placar& placar,
            const char* mensagem, uint16_t corFundo) {
  limpar(corFundo);
  desenharPlacar(placar);
  desenharDicas(desafio);
  escrever(MARGEM, Y_MENSAGEM, 2, mensagem);
  desenharRodape(placar.pontos);
}

void tempo(uint16_t segundosRestantes) {
  const bool acabando = segundosRestantes <= ALERTA_TEMPO_S;
  tft.setTextColor(acabando ? ST77XX_YELLOW : COR_TEXTO, corFundoAtual);

  char texto[6];
  snprintf(texto, sizeof(texto), "%3us", (unsigned)segundosRestantes);
  escrever(X_TEMPO, Y_PLACAR, 2, texto);

  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void entrada(const char* digitado) {
  // Completa com espaços para apagar dígitos removidos com a tecla D
  char texto[config::TAMANHO_SENHA + 1];
  snprintf(texto, sizeof(texto), "%-*s", config::TAMANHO_SENHA, digitado);
  escrever(MARGEM, Y_ENTRADA, 4, texto);
}

void mensagem(const char* texto) {
  tft.fillRect(0, Y_MENSAGEM, LARGURA, 2 * ALTURA_CARACTERE, corFundoAtual);
  escrever(MARGEM, Y_MENSAGEM, 2, texto);
}

void dica(uint8_t origem, const char* conteudo) {
  constexpr uint16_t ALTURA_PAINEL = Y_RODAPE - Y_PAINEL_DICA - 4;
  constexpr uint16_t Y_TEXTO       = Y_PAINEL_DICA + ALTURA_CARACTERE + 4;
  tft.fillRect(0, Y_PAINEL_DICA, LARGURA, ALTURA_PAINEL, corFundoAtual);

  char titulo[24];
  snprintf(titulo, sizeof(titulo), "Dica do Grupo %u:", (unsigned)origem);
  tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
  escrever(MARGEM, Y_PAINEL_DICA, 1, titulo);
  tft.setTextColor(COR_TEXTO, corFundoAtual);

  if (origem == 5 && desenharRadarG5(Y_TEXTO, conteudo)) return;
  escreverQuebrado(Y_TEXTO, conteudo, 3);
}

void rodape(const char* esquerda, const char* direita) {
  tft.fillRect(0, Y_RODAPE, LARGURA, ALTURA_CARACTERE, corFundoAtual);

  const int larguraDireita = strlen(direita) * LARGURA_CARACTERE;
  escrever(LARGURA - MARGEM - larguraDireita, Y_RODAPE, 1, direita);

  // Um caractere de folga entre os dois textos
  const int cabem = (LARGURA - 2 * MARGEM - larguraDireita) / LARGURA_CARACTERE - 1;
  if (cabem <= 0) return;
  char texto[64];
  snprintf(texto, sizeof(texto), "%.*s", cabem, esquerda);
  escrever(MARGEM, Y_RODAPE, 1, texto);
}

void fimDeJogo(uint32_t pontos, uint32_t recorde, bool novoRecorde,
               const char* ultimaSenha) {
  limpar(COR_ALERTA);
  escrever(MARGEM, 6, 3, "BOOM!");

  char texto[32];
  snprintf(texto, sizeof(texto), "Senha era %s", ultimaSenha);
  escrever(MARGEM, 40, 2, texto);

  snprintf(texto, sizeof(texto), "Pontos: %lu", (unsigned long)pontos);
  escrever(MARGEM, 66, 2, texto);

  if (novoRecorde) {
    escrever(MARGEM, 90, 2, "Novo recorde!");
  } else {
    snprintf(texto, sizeof(texto), "Recorde: %lu", (unsigned long)recorde);
    escrever(MARGEM, 90, 2, texto);
  }
  escrever(MARGEM, Y_RODAPE, 1, "Aperte # para voltar");
}

void aviso(const char* titulo, const char* detalhe, const char* rodape,
           uint16_t corFundo) {
  limpar(corFundo);
  escrever(MARGEM, 6, 3, titulo);
  escrever(MARGEM, 50, 2, detalhe);
  if (rodape) escrever(MARGEM, Y_RODAPE, 1, rodape);
}

}  // namespace tela
