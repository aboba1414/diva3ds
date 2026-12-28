.section .rodata
.balign 4
.global shader_start,shader_end
shader_start:
.incbin "build/shader.shbin"
shader_end:
.balign 4
.global shader_skin_start,shader_skin_end
shader_skin_start:
.incbin "build/shader_skin.shbin"
shader_skin_end:
