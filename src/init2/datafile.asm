; datafile: the 256x256 16-bpp TIM INIT2's menu screens draw from; InitializeOptionsGraphics uploads
; its pixels, which start after the 20-byte TIM header (dongleTim + 5 words), with LoadImage.  The TIM is not
; in the tree: the one-time setup (tools/setup.py) cuts it from the user's retail INIT2.EXE into exe_assets/init2/.
        opt     c+
        section datasection

        xdef    dongleTim

        cnop    0,4
dongleTim:
        incbin  "dongle.tim"
