# Interface Web — PS Titans (Grupo 3)

Este documento descreve a arquitetura, as tecnologias utilizadas, os requisitos do sistema e as instruções para executar a interface web do projeto.

---

## 🛠️ Tecnologias Utilizadas

### Front-end
| Tecnologia | Finalidade |
| :--- | :--- |
| **HTML5** | Estruturação semântica da página |
| **CSS3** | Estilização e layout responsivo |
| **JavaScript** | Interatividade e lógica de cliente |
| **React** | Construção de componentes e gerenciamento da interface |

### Back-end
| Tecnologia | Finalidade |
| :--- | :--- |
| **Node.js** | Ambiente de execução e processamento do servidor |

### APIs e Integrações
| API | Finalidade |
| :--- | :--- |
| **API própria (REST)** | Recebe os comandos lidos pelo site e os processa no servidor |
| **Gamepad API (Web API)** | Leitura nativa de controles/gamepads conectados no navegador, detectando botões e analógicos para controlar a interface ou o jogo |

### Ferramentas de Desenvolvimento
* **Git / GitHub** — Controle de versão e colaboração
* **VS Code** — Editor de código-fonte
* **npm** — Gerenciamento de pacotes e scripts

---

## 📋 Especificação de Requisitos

### Requisitos Funcionais (RF)
| ID | Requisito | Descrição |
| :--- | :--- | :--- |
| **RF01** | Detecção de controles | O sistema deve reconhecer automaticamente gamepads/controles conectados ao dispositivo do usuário por meio da Gamepad API. |
| **RF02** | Leitura de entradas | O sistema deve capturar e interpretar em tempo real os comandos enviados pelos botões e analógicos do controle conectado. |
| **RF03** | Controle da interface | O sistema deve permitir que o usuário navegue ou controle a interface/aplicação diretamente através dos comandos lidos do gamepad. |
| **RF04** | Envio de comandos | O front-end deve transmitir os comandos capturados para o servidor utilizando requisições via API REST própria. |
| **RF05** | Processamento no back-end | O servidor em Node.js deve receber, validar e processar os comandos enviados pela interface web. |

### Requisitos Não Funcionais (RNF)
| ID | Categoria | Requisito | Descrição |
| :--- | :--- | :--- | :--- |
| **RNF01** | Compatibilidade | Suporte à Gamepad API | A interface deve ser executada em navegadores modernos com suporte nativo à Web Gamepad API, HTML5, CSS3 e JS. |
| **RNF02** | Arquitetura Front-end | Desenvolvimento em React | A interface web deve ser construída utilizando a biblioteca React. |
| **RNF03** | Arquitetura Back-end | Ambiente Node.js | O processamento lógico do servidor e o roteamento da API REST devem ser executados em ambiente Node.js. |
| **RNF04** | Comunicação | Padrão REST | A integração entre o cliente (interface) e o servidor deve seguir a arquitetura REST. |
| **RNF05** | Desempenho | Baixa latência | A leitura dos botões/analógicos e o envio dos comandos via API devem ocorrer com tempo de resposta adequado para controle em tempo real. |

### Requisitos de Ambiente e Infraestrutura (RI)
| ID | Recurso | Especificação |
| :--- | :--- | :--- |
| **RI01** | Controle de Versão | Git instalado para clonagem e versionamento do repositório (`PS_Titans-Gp3`). |
| **RI02** | Gerenciador de Pacotes | Node.js e **npm** instalados para instalação das dependências e execução do ambiente. |
| **RI03** | Estrutura de Diretórios | O projeto deve ser executado a partir do diretório específico `interface/site`. |

---

## 🚀 Como Executar a Interface

Siga os passos abaixo no seu terminal para rodar o projeto localmente:

```bash
# 1. Clonar o repositório
git clone https://github.com/Matheus-S-Camargo/PS_Titans-Gp3

# 2. Acessar o diretório da interface
cd PS_Titans-Gp3/interface

# 3. Instalar as dependências do projeto
npm install

# 4. Iniciar o servidor de desenvolvimento
npm run dev
```