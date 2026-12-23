    .section .rodata
    .balign 16
    .global hamburbur_pack
    .hidden hamburbur_pack
    .global hamburbur_pack_end
    .hidden hamburbur_pack_end
hamburbur_pack:
    .incbin "menu.pack"
hamburbur_pack_end:
    .byte 0
    .balign 16
    .global hamburbur_emotes
    .hidden hamburbur_emotes
    .global hamburbur_emotes_end
    .hidden hamburbur_emotes_end
hamburbur_emotes:
    .incbin "emotes.pack"
hamburbur_emotes_end:
    .byte 0
    .balign 16
    .global hamburbur_voice
    .hidden hamburbur_voice
    .global hamburbur_voice_end
    .hidden hamburbur_voice_end
hamburbur_voice:
    .incbin "voice.pack"
hamburbur_voice_end:
    .byte 0
