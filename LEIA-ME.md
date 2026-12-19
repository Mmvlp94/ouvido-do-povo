# Meia Noite Ouvido do Povo (VST3)

Simulador da Meia Noite Produções de onde a música vai tocar. Coloque no master e alterne entre os aparelhos para conferir a mix:

- **Original:** sinal sem processamento (transparente), para comparar.
- **Celular:** alto-falante de celular Android. Mono, sem graves, médios duros.
- **Caixinha:** caixinha Bluetooth de churrasco. Grave inflado que o DSP segura no volume alto.
- **Paredão:** paredão automotivo. Sub enorme, corneta, mono e limitado.
- **Fone:** fone que vem com o celular. Pouco grave, agudo áspero.

## Controles

- **Volume do aparelho:** quanto mais alto, mais o aparelho comprime e distorce, como na vida real. O nível percebido continua igual.
- **Saída:** ganho final.
- **Nível igualado:** mantém o mesmo loudness em todos os aparelhos (calibração com ruído rosa mais uma correção automática lenta), para você julgar o timbre e não o volume.

## Qualidade

Saturação com oversampling 2x, compressão de graves com crossover Linkwitz-Riley, troca de aparelho com crossfade de 40 ms (sem clique) e limitador de segurança transparente em -0,3 dBFS. Latência de ~49 samples, compensada pela DAW.

As curvas são modeladas a partir do comportamento típico de cada tipo de aparelho, não medidas de um modelo específico. Os valores ficam em `Source/Devices.h`.

Fontes: Bebas Neue e Inter (SIL Open Font License). Código sob AGPLv3 (JUCE na licença gratuita).
