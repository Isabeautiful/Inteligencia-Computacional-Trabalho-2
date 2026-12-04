# Referência do artigo para comparação

**Zhang, Z.; Guo, X.; Wu, D.; Baoyin, H.; Li, J.; Topputo, F.** “Global Optimality in Multi-Flyby Asteroid Trajectory Optimization: Theory and Application Techniques.” *Journal of Guidance, Control, and Dynamics*, 2026. DOI: [10.2514/1.G009335](https://doi.org/10.2514/1.G009335). Preprint acessível: [arXiv:2508.02904](https://arxiv.org/abs/2508.02904).

## Caso 1 — GTOC4 impulsivo (comparação física mais próxima)

- Sequência fixa de **48 flybys + 1 rendezvous** (49 alvos após a Terra).
- Modelo impulsivo bi-impulso; a DP otimiza a trajetória para uma sequência dada.
- Com refinamento adaptativo, o artigo reporta **ΔV = 25.210,4 m/s** e **massa final = 636,7 kg**.
- Para passo inicial de 32 dias, o tempo total informado é **12,428 s**.
- A tabela com todos os passos está em `article_zhang_2026_case1_table1.csv`. O programa `article_sequence_benchmark` tenta reproduzir a sequência GTOC4 cadastrada no repositório para checar o ΔV local contra esse valor.

Esta é a referência mais próxima do nosso modelo bi-impulsivo. Ainda assim, não é uma comparação direta de qualidade enquanto a nossa rota tiver outro número de flybys e outra sequência. O artigo usa a DP para refinar uma sequência já fornecida; nossa metaheurística tenta selecionar a sequência.

## Caso 3 — GTOC4 original de baixo empuxo (referência contextual)

- Sequência de **49 flybys + 1 rendezvous** (50 alvos após a Terra).
- Modelo de baixo empuxo, com estimador de alcançabilidade e otimização indireta posterior.
- A tabela do artigo mostra massa final de **519,9 kg** e o texto reporta runtime total de **35,9 horas**.

Não comparar diretamente o ΔV da nossa DP impulsiva com esta massa de baixo empuxo. São modelos de propulsão diferentes.

## Leitura recomendada

O artigo deixa explícita a separação entre (1) busca global da sequência e (2) otimização da trajetória para uma sequência predefinida. O nosso projeto trabalha na primeira etapa por meio de Beam Search + Busca Tabu + SA, usando a DP original como avaliador da segunda etapa.
