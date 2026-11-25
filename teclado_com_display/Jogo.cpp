#include "Jogo.h"

#include "Log.h"
#include "Recorde.h"

// =============================================================================
//  Interface pública
// =============================================================================

void Jogo::iniciar(uint32_t agora) {
  irParaMenu(agora);
}

void Jogo::atualizar(uint32_t agora) {
  sincronizarComCentral(agora);

  switch (estado_) {
    case Estado::AGUARDANDO_VEZ:
      if (rede::minhaVez()) novaRodada(agora);
      break;

    case Estado::DIGITANDO:
      atualizarCronometro(agora);
      break;

    case Estado::CONFERINDO:
      if (esperou(agora, config::PAUSA_CONFERENCIA_MS)) conferirSenha(agora);
      break;

    case Estado::BLOQUEADO:
      atualizarCronometro(agora);  // o relógio continua correndo no bloqueio
      if (estado_ == Estado::BLOQUEADO && esperou(agora, config::BLOQUEIO_MS)) {
        voltarADigitar(agora);
      }
      break;

    case Estado::MOSTRANDO_DICA:
      atualizarCronometro(agora);  // o relógio continua correndo
      if (estado_ == Estado::MOSTRANDO_DICA && esperou(agora, config::TEMPO_RESULTADO_MS)) {
        sairDaNossaDica(agora);
      }
      break;

    case Estado::RODADA_VENCIDA:
      if (modoCentral_) break;  // SOLVED é um por partida: fica desarmado
      if (esperou(agora, config::TEMPO_RESULTADO_MS)) {
        nivel_++;
        novaRodada(agora);
      }
      break;

    case Estado::TEMPO_ESGOTADO:
      if (esperou(agora, config::TEMPO_RESULTADO_MS)) {
        if (vidas_ > 0) novaRodada(agora);
        else            fimDeJogo(agora);
      }
      break;

    case Estado::MENU:
    case Estado::FIM_DE_JOGO:
      break;  // só reagem a teclas
  }
}

void Jogo::tratarTecla(char tecla, uint32_t agora) {
  switch (estado_) {
    case Estado::MENU:
      if (tecla == config::TECLA_CONFIRMAR) novaPartida(agora, false);
      break;

    case Estado::FIM_DE_JOGO:
      if (tecla == config::TECLA_CONFIRMAR) irParaMenu(agora);
      break;

    case Estado::DIGITANDO:
      if      (tecla == config::TECLA_LIMPAR) limparEntrada();
      else if (tecla == config::TECLA_APAGAR) apagarUltimoDigito();
      else if (tecla == config::TECLA_DICA)   enviarNossaDica(agora);
      else if (isdigit(tecla))                digitar(tecla, agora);
      break;

    default:
      break;  // teclado travado nos demais estados
  }
}

// =============================================================================
//  Transições
// =============================================================================

void Jogo::irParaMenu(uint32_t agora) {
  modoCentral_ = false;
  mudarEstado(Estado::MENU, agora);
  tela::menu(recorde::carregar());
}

void Jogo::novaPartida(uint32_t agora, bool central) {
  LOG("Nova partida (%s)", central ? "Central" : "standalone");
  modoCentral_ = central;
  if (central) {  // dicas da partida anterior não valem mais
    origemDica_  = 0;
    dicaEnviada_ = false;
  }
  nivel_  = 1;
  vidas_  = config::VIDAS_INICIAIS;
  pontos_ = 0;
  if (central && !rede::minhaVez()) aguardarVez(agora);
  else                              novaRodada(agora);
}

void Jogo::novaRodada(uint32_t agora) {
  desafio_     = gerarDesafio(maiorNumeroAtomico());
  fimRodadaMs_ = agora + duracaoRodadaSegundos() * 1000UL;
  LOG("Rodada: nivel %u, vidas %u, senha %s", nivel_, vidas_, desafio_.senha);
  voltarADigitar(agora);
}

void Jogo::voltarADigitar(uint32_t agora) {
  limparEntrada();
  mudarEstado(Estado::DIGITANDO, agora);
  mostrarRodada("Digite a senha:", tela::COR_NORMAL, agora);
}

void Jogo::conferirSenha(uint32_t agora) {
  LOG("Conferindo %s (certa: %s)", entrada_, desafio_.senha);
  if (strcmp(entrada_, desafio_.senha) == 0) venceuRodada(agora);
  else                                       errouSenha(agora);
}

void Jogo::venceuRodada(uint32_t agora) {
  if (modoCentral_) rede::publicarResolvido();
  segundosQuandoVenceu_ = segundosRestantes(agora);
  pontos_ += nivel_ * config::PONTOS_POR_NIVEL + segundosQuandoVenceu_;

  mudarEstado(Estado::RODADA_VENCIDA, agora);
  if (modoCentral_) {  // desarmado até o fim: tela de espera com a dica
    mostrarEspera();
    return;
  }
  mostrarRodada("Desarmado!", tela::COR_ACERTO, agora);
  tela::entrada(entrada_);
}

void Jogo::errouSenha(uint32_t agora) {
  if (modoCentral_) rede::publicarErro();
  if (vidas_ > 0) vidas_--;
  // Na Central quem declara a derrota é ela (DEFEAT após 3 strikes)
  if (vidas_ == 0 && !modoCentral_) {
    fimDeJogo(agora);
    return;
  }
  mudarEstado(Estado::BLOQUEADO, agora);
  mostrarRodada("Senha errada!", tela::COR_ERRO, agora);
  tela::entrada(entrada_);
}

void Jogo::esgotouTempo(uint32_t agora) {
  vidas_--;
  mudarEstado(Estado::TEMPO_ESGOTADO, agora);

  char mensagem[24];
  snprintf(mensagem, sizeof(mensagem), "Tempo! Era %s", desafio_.senha);
  mostrarRodada(mensagem, tela::COR_ERRO, agora);
}

void Jogo::fimDeJogo(uint32_t agora) {
  mudarEstado(Estado::FIM_DE_JOGO, agora);
  const bool novoRecorde = recorde::registrar(pontos_);
  tela::fimDeJogo(pontos_, recorde::carregar(), novoRecorde, desafio_.senha);
}

// =============================================================================
//  Central (MQTT)
// =============================================================================

void Jogo::sincronizarComCentral(uint32_t agora) {
  // shortcut: reage só a mudanças de jogo/estado; um START repetido sem
  // RESET no meio não reinicia a partida. Se a Central fizer isso, trocar
  // por um contador de partidas em Rede.
  const rede::EstadoPartida atual = rede::estadoPartida();
  if (atual != estadoCentral_) {
    estadoCentral_ = atual;
    LOG("Central: estado %d (0=ESPERA 1=RODANDO 2=VITORIA 3=DERROTA)", (int)atual);
    switch (atual) {
      case rede::EstadoPartida::RODANDO:
        novaPartida(agora, true);
        return;
      case rede::EstadoPartida::ESPERA:
        if (modoCentral_) irParaMenu(agora);
        return;
      case rede::EstadoPartida::VITORIA:
      case rede::EstadoPartida::DERROTA:
        if (modoCentral_) encerrarPartidaCentral(atual == rede::EstadoPartida::VITORIA, agora);
        return;
    }
  }

  // Dica nova: guarda e mostra (continua valendo após o SOLVED)
  uint8_t     origem;
  const char* conteudo;
  if (rede::novaDica(origem, conteudo)) {
    origemDica_ = origem;
    strlcpy(conteudoDica_, conteudo, sizeof(conteudoDica_));
    if (modoCentral_) {
      if (estado_ == Estado::MOSTRANDO_DICA)   {}  // redesenha ao sair dela
      else if (naMinhaRodada())                desenharRodapeCentral();
      else if (estado_ != Estado::FIM_DE_JOGO) mostrarEspera();
    }
  }

  // Perdeu a vez no meio da rodada: trava o teclado até ser liberado de novo
  if (modoCentral_ && naMinhaRodada() && !rede::minhaVez()) aguardarVez(agora);
}

void Jogo::aguardarVez(uint32_t agora) {
  mudarEstado(Estado::AGUARDANDO_VEZ, agora);
  mostrarEspera();
}

void Jogo::enviarNossaDica(uint32_t agora) {
  // Sem Central não há para quem mandar: só mostra a prévia
  if (!modoCentral_) {
    mostrarNossaDica("Previa (sem envio)", agora);
    return;
  }
  if (dicaEnviada_) {  // não reenvia, mas deixa ver de novo
    mostrarNossaDica("Ja enviada", agora);
    return;
  }
  char conteudo[24];
  montarNossaDica(conteudo, sizeof(conteudo));
  if (!rede::enviarDicaAleatoria(conteudo)) {
    tela::mensagem("Sem conexao!");
    return;
  }
  dicaEnviada_ = true;
  mostrarNossaDica("Enviada a Central", agora);
}

void Jogo::montarNossaDica(char* destino, size_t tamanho) const {
  // Soma dos dígitos: ajuda a conferir o palpite sem revelar nenhum dígito
  unsigned soma = 0;
  for (const char* c = desafio_.senha; *c; c++) soma += *c - '0';
  snprintf(destino, tamanho, "Soma digitos: %u", soma);
}

void Jogo::mostrarNossaDica(const char* situacao, uint32_t agora) {
  // Mesmo painel que os outros grupos desenham ao receber nossa dica
  char conteudo[24];
  montarNossaDica(conteudo, sizeof(conteudo));
  char payload[40];
  snprintf(payload, sizeof(payload), "MQTT: %s", conteudo);

  mudarEstado(Estado::MOSTRANDO_DICA, agora);
  tela::aviso("SUA DICA", situacao, payload, tela::COR_NORMAL);
  tela::dica(config::MODULO_ID, conteudo);
  tela::tempo(segundosRestantes(agora));
}

void Jogo::sairDaNossaDica(uint32_t agora) {
  // Volta à rodada sem perder o que já foi digitado
  mudarEstado(Estado::DIGITANDO, agora);
  mostrarRodada("Digite a senha:", tela::COR_NORMAL, agora);
  tela::entrada(entrada_);
}

void Jogo::mostrarEspera() {
  if (estado_ == Estado::RODADA_VENCIDA) {
    tela::aviso("DESARMADO!", "Aguarde a equipe", nullptr, tela::COR_ACERTO);
  } else {
    tela::aviso("AGUARDE", "Vez de outro grupo", nullptr, tela::COR_NORMAL);
  }
  if (origemDica_) tela::dica(origemDica_, conteudoDica_);
  desenharRodapeCentral();
}

void Jogo::desenharRodapeCentral() {
  char serial[12];
  snprintf(serial, sizeof(serial), "SN: %s", rede::serial());
  // Na nossa vez a dica cabe só resumida aqui; fora dela o painel mostra tudo
  char resumo[72] = "";
  if (origemDica_ && naMinhaRodada()) {
    snprintf(resumo, sizeof(resumo), "G%u: %s", (unsigned)origemDica_, conteudoDica_);
  }
  tela::rodape(resumo, serial);
}

bool Jogo::naMinhaRodada() const {
  return estado_ == Estado::DIGITANDO || estado_ == Estado::CONFERINDO ||
         estado_ == Estado::BLOQUEADO || estado_ == Estado::MOSTRANDO_DICA;
}

void Jogo::encerrarPartidaCentral(bool vitoria, uint32_t agora) {
  mudarEstado(Estado::FIM_DE_JOGO, agora);
  recorde::registrar(pontos_);

  char detalhe[24];
  snprintf(detalhe, sizeof(detalhe), "Pontos: %lu", (unsigned long)pontos_);
  tela::aviso(vitoria ? "VITORIA!" : "BOOM!", detalhe, "Aperte # para voltar",
              vitoria ? tela::COR_ACERTO : tela::COR_ALERTA);
}

// =============================================================================
//  Entrada do jogador
// =============================================================================

void Jogo::digitar(char tecla, uint32_t agora) {
  if (digitados_ >= config::TAMANHO_SENHA) return;

  entrada_[digitados_++] = tecla;
  entrada_[digitados_]   = '\0';
  tela::entrada(entrada_);

  if (digitados_ == config::TAMANHO_SENHA) mudarEstado(Estado::CONFERINDO, agora);
}

void Jogo::apagarUltimoDigito() {
  if (digitados_ == 0) return;
  entrada_[--digitados_] = '\0';
  tela::entrada(entrada_);
}

void Jogo::limparEntrada() {
  digitados_  = 0;
  entrada_[0] = '\0';
  if (estado_ == Estado::DIGITANDO) tela::entrada(entrada_);
}

// =============================================================================
//  Tempo da rodada e dificuldade
// =============================================================================

void Jogo::atualizarCronometro(uint32_t agora) {
  const uint16_t restantes = segundosRestantes(agora);
  if (restantes == 0 && !modoCentral_) {  // na Central o fim do tempo vira DEFEAT
    esgotouTempo(agora);
    return;
  }
  if (restantes != ultimoSegundoMostrado_) {
    ultimoSegundoMostrado_ = restantes;
    tela::tempo(restantes);
  }
}

uint16_t Jogo::segundosRestantes(uint32_t agora) const {
  if (modoCentral_) return rede::tempoCentral();
  // Subtração com sinal: funciona mesmo quando millis() dá a volta
  const int32_t faltamMs = (int32_t)(fimRodadaMs_ - agora);
  if (faltamMs <= 0) return 0;
  return (faltamMs + 999) / 1000;  // arredonda para cima: "1s" até o fim
}

uint16_t Jogo::duracaoRodadaSegundos() const {
  const uint16_t reducao = (nivel_ - 1) * config::REDUCAO_TEMPO_POR_NIVEL_S;
  if (reducao >= config::TEMPO_RODADA_INICIAL_S - config::TEMPO_RODADA_MINIMO_S) {
    return config::TEMPO_RODADA_MINIMO_S;
  }
  return config::TEMPO_RODADA_INICIAL_S - reducao;
}

uint8_t Jogo::maiorNumeroAtomico() const {
  const uint16_t maior = config::NUMERO_ATOMICO_NIVEL_1 +
                         (nivel_ - 1) * config::AUMENTO_NUMERO_POR_NIVEL;
  return maior < config::NUMERO_ATOMICO_MAXIMO ? maior : config::NUMERO_ATOMICO_MAXIMO;
}

// =============================================================================
//  Auxiliares
// =============================================================================

void Jogo::mudarEstado(Estado novo, uint32_t agora) {
  // Mesma ordem do enum Jogo::Estado
  static const char* const NOMES[] = {"MENU", "AGUARDANDO_VEZ", "DIGITANDO", "CONFERINDO",
                                      "BLOQUEADO", "MOSTRANDO_DICA", "RODADA_VENCIDA",
                                      "TEMPO_ESGOTADO",
                                      "FIM_DE_JOGO"};
  LOG("Estado: %s -> %s", NOMES[(int)estado_], NOMES[(int)novo]);
  estado_         = novo;
  inicioEstadoMs_ = agora;
}

bool Jogo::esperou(uint32_t agora, uint32_t duracaoMs) const {
  return agora - inicioEstadoMs_ >= duracaoMs;
}

Placar Jogo::placar(uint32_t agora) const {
  const uint16_t segundos = (estado_ == Estado::RODADA_VENCIDA)
                              ? segundosQuandoVenceu_
                              : segundosRestantes(agora);
  return {nivel_, vidas_, segundos, pontos_};
}

void Jogo::mostrarRodada(const char* mensagem, uint16_t corFundo, uint32_t agora) {
  const Placar atual = placar(agora);
  ultimoSegundoMostrado_ = atual.segundosRestantes;
  tela::rodada(desafio_, atual, mensagem, corFundo);
  if (modoCentral_) desenharRodapeCentral();  // pontos dão lugar a dica + serial
}
