# Projeto 3 — Redes Industriais de Comunicação

<p align="center">
  <img src="https://img.shields.io/badge/UNESP-Sorocaba-1F4E79?style=for-the-badge&logo=academia&logoColor=white">
  <img src="https://img.shields.io/badge/RIC-Projeto%20Acadêmico-6C63FF?style=for-the-badge">
  <img src="https://img.shields.io/badge/ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white">
  <img src="https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white">
  <img src="https://img.shields.io/badge/Python-3776AB?style=for-the-badge&logo=python&logoColor=white">
  <img src="https://img.shields.io/badge/FastAPI-009688?style=for-the-badge&logo=fastapi&logoColor=white">
  <img src="https://img.shields.io/badge/Node--RED-8F0000?style=for-the-badge&logo=nodered&logoColor=white">
</p>

<p align="center">
  Sistema de monitoramento e controle IoT desenvolvido para a disciplina de
  <strong>Redes Industriais de Comunicação — RIC</strong>, do curso de
  <strong>Engenharia de Controle e Automação</strong> da
  <strong>UNESP — Sorocaba</strong>.
</p>

---

## Sobre o projeto

Este repositório reúne o desenvolvimento do **Projeto 3 da disciplina de Redes Industriais de Comunicação (RIC)**.

O projeto consiste em um sistema IoT baseado em ESP32, integrado a um backend desenvolvido em Python com FastAPI. A aplicação permite acompanhar informações do dispositivo, visualizar dados de funcionamento e realizar comandos de controle por meio de uma interface web.

O sistema também conta com um simulador, permitindo testar as funcionalidades sem depender exclusivamente do hardware físico.

## Arquitetura do sistema

```text
                 +----------------------+
                 |    Interface Web     |
                 +----------+-----------+
                            |
                            | HTTP / REST
                            |
                 +----------v-----------+
                 |        FastAPI       |
                 |        Backend      |
                 +----------+-----------+
                            |
                 +----------+-----------+
                 |                      |
        +--------v--------+    +--------v--------+
        |    ESP32 Real   |    |    Simulador    |
        |                 |    |      ESP32      |
        +-----------------+    +-----------------+
                            |
                 +----------v-----------+
                 |       Node-RED       |
                 |   Dashboard / IOT    |
                 +----------------------+
```

O backend centraliza a comunicação entre o dispositivo, o simulador e as interfaces de supervisão.

## Tecnologias utilizadas

<p align="center">
  <img src="https://skillicons.dev/icons?i=cpp,arduino,python,fastapi,html,css,js,git,github,vscode">
</p>

- **C++ / Arduino:** programação do ESP32.
- **Python / FastAPI:** backend e comunicação com os dispositivos.
- **HTML, CSS e JavaScript:** interface web.
- **Node-RED:** supervisão e integração do sistema.
- **Git e GitHub:** versionamento do projeto.

## Estrutura do repositório

```text
Trabalho_03_RIC/
│
├── Codes/
│   ├── backend/          # Backend e API
│   └── ...               # Demais códigos do projeto
│
├── NodeRed/
│   ├── flows-template.json  # Fluxo completo do Node-RED
│   └── README.md            # Informações do fluxo
│
└── README.md             # Documentação geral
```

## Funcionalidades

- Comunicação entre ESP32 e backend.
- Monitoramento dos dados do dispositivo.
- Controle remoto de atuadores.
- Simulação do dispositivo físico.
- Identificação da fonte de dados ativa.
- Supervisão por dashboard no Node-RED.
- Interface web para monitoramento e controle.

## Node-RED

O projeto utiliza o Node-RED como ferramenta complementar de supervisão e controle.

O fluxo completo, incluindo os nós Function e suas configurações, está disponível em:

```text
NodeRed/flows-template.json
```

## Execução

A execução do sistema envolve a inicialização do backend, seguida da conexão do ESP32 ou do simulador e da abertura das interfaces de monitoramento.

As instruções específicas de instalação e execução estão organizadas nos respectivos diretórios do projeto.

## Organização acadêmica

**Universidade:** Universidade Estadual Paulista "Júlio de Mesquita Filho" — UNESP  
**Unidade:** Instituto de Ciência e Tecnologia de Sorocaba — ICTS  
**Curso:** Engenharia de Controle e Automação  
**Disciplina:** Redes Industriais de Comunicação — RIC  
**Projeto:** Projeto 3

---

<p align="center">
  <strong>UNESP — Instituto de Ciência e Tecnologia de Sorocaba</strong><br>
  Engenharia de Controle e Automação
</p>
