! Check architectural spill slots, window overflow/fill, and flush reloads.
        .section ".rodata"
.Lsuccess: .asciz "twindow completed with great success"
.Lfailure: .asciz "twindow failed"
        .section ".text"
        .align 4
        .global main
        .type main, #function
main:
        save %sp, -96, %sp
        ! Preserve ABI global registers used by the test walker.
        mov %g2, %l2
        mov %g3, %l3
        mov %g4, %l4
        mov %g5, %l5
        mov 40, %o0
        call .Lwalk
         nop
        mov %l2, %g2
        mov %l3, %g3
        mov %l4, %g4
        mov %l5, %g5
        tst %o0
        bne .Lmain_bad
         nop
        set .Lsuccess, %o0
        call puts
         nop
        mov 0, %i0
        ret
         restore
.Lmain_bad:
        set .Lfailure, %o0
        call puts
         nop
        mov 1, %i0
        ret
         restore
        .size main, .-main

        .macro CHECK_SAVED reg, offset
        ld [%sp + \offset], %g3
        cmp %g3, \reg
        bne .Lbad
         nop
        .endm
        .macro CHECK_SLOT offset, value
        ld [%g1 + \offset], %g3
        set \value, %g4
        cmp %g3, %g4
        bne .Lbad
         nop
        .endm
        .macro CHECK_LIVE reg, value
        set \value, %g4
        cmp \reg, %g4
        bne .Lbad
         nop
        .endm
.Lwalk:
        save %sp, -128, %sp
        set 0x12345678, %l0
        xor %l0, %i0, %l0
        set 0x89abcdef, %l1
        set 0x01020304, %l2
        set 0x55667788, %l3
        set 0x10203040, %l4
        set 0xaabbccdd, %l5
        set 0x13579bdf, %l6
        set 0x2468ace0, %l7
        set 0x11223344, %i1
        set 0x22334455, %i2
        set 0x33445566, %i3
        set 0x44556677, %i4
        set 0x66778899, %i5
        tst %i0
        be .Lflush
         sub %i0, 1, %o0
        call .Lwalk
         nop
        tst %o0
        bne .Lbad
         nop
        ba .Lcheck_live
         nop
.Lflush:
        ! Flush from a callee: the ABI requires caller windows in memory.
        call .Lflush_windows
         nop
        CHECK_SAVED %l0, 0
        CHECK_SAVED %l1, 4
        CHECK_SAVED %l2, 8
        CHECK_SAVED %l3, 12
        CHECK_SAVED %l4, 16
        CHECK_SAVED %l5, 20
        CHECK_SAVED %l6, 24
        CHECK_SAVED %l7, 28
        CHECK_SAVED %i0, 32
        CHECK_SAVED %i1, 36
        CHECK_SAVED %i2, 40
        CHECK_SAVED %i3, 44
        CHECK_SAVED %i4, 48
        CHECK_SAVED %i5, 52
        CHECK_SAVED %i6, 56
        CHECK_SAVED %i7, 60

        ! Guest byte loads must see big-endian register contents.
        ldub [%sp], %g3
        cmp %g3, 0x12
        bne .Lbad
         nop
        ldub [%sp + 1], %g3
        cmp %g3, 0x34
        bne .Lbad
         nop
        ldub [%sp + 2], %g3
        cmp %g3, 0x56
        bne .Lbad
         nop
        ldub [%sp + 3], %g3
        cmp %g3, 0x78
        bne .Lbad
         nop
        ! Forty saves exceed the hardware window count: inspect old spilled frames too.
        mov %sp, %g1
        mov 0, %g2
.Lframes:
        ld [%g1], %g3
        set 0x12345678, %g4
        xor %g4, %g2, %g4
        cmp %g3, %g4
        bne .Lbad
         nop
        CHECK_SLOT 4, 0x89abcdef
        CHECK_SLOT 8, 0x01020304
        CHECK_SLOT 12, 0x55667788
        CHECK_SLOT 16, 0x10203040
        CHECK_SLOT 20, 0xaabbccdd
        CHECK_SLOT 24, 0x13579bdf
        CHECK_SLOT 28, 0x2468ace0
        CHECK_SLOT 36, 0x11223344
        CHECK_SLOT 40, 0x22334455
        CHECK_SLOT 44, 0x33445566
        CHECK_SLOT 48, 0x44556677
        CHECK_SLOT 52, 0x66778899

        ld [%g1 + 32], %g3
        cmp %g3, %g2
        bne .Lbad
         nop
        inc %g2
        cmp %g2, 41
        bl .Lframes
         ld [%g1 + 56], %g1
        ! Emulate an unwinder editing the caller's saved local and input registers.
        ld [%sp + 56], %g1
        set 0xa1b2c3d4, %g3
        st %g3, [%g1 + 12]
        set 0x0badcafe, %g3
        st %g3, [%g1 + 36]
.Lcheck_live:
        set 0x12345678, %g4
        xor %g4, %i0, %g4
        cmp %l0, %g4
        bne .Lbad
         nop
        CHECK_LIVE %l1, 0x89abcdef
        CHECK_LIVE %l2, 0x01020304
        CHECK_LIVE %l4, 0x10203040
        CHECK_LIVE %l5, 0xaabbccdd
        CHECK_LIVE %l6, 0x13579bdf
        CHECK_LIVE %l7, 0x2468ace0
        CHECK_LIVE %i2, 0x22334455
        CHECK_LIVE %i3, 0x33445566
        CHECK_LIVE %i4, 0x44556677
        CHECK_LIVE %i5, 0x66778899
        cmp %i0, 1
        be .Ledited
         nop
        CHECK_LIVE %l3, 0x55667788
        CHECK_LIVE %i1, 0x11223344
        ba .Lgood
         nop
.Ledited:
        CHECK_LIVE %l3, 0xa1b2c3d4
        CHECK_LIVE %i1, 0x0badcafe
.Lgood:
        mov 0, %i0
        ret
         restore
.Lbad:
        mov 1, %i0
        ret
         restore
! A flush need not spill its own executing window, only its callers.
.Lflush_windows:
        save %sp, -96, %sp
        ta 3
        ret
         restore
        .section .note.GNU-stack,"",@progbits
