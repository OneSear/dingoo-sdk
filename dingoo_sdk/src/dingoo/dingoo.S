# Functions of the firmware. When it loads an application, it writes the address of each of them in these jumps: until then,
# they lead nowhere. elf2app writes in the application the list of the ones it finds in tools/elf2app/import.

	.macro function name
	.globl \name
	.type \name, @function
\name:
	j \name
	nop
	.endm

	.text
	.set noreorder

# int _start_on_stack(int (*function)(char*), char* argument, void* top)
# Calls the function on another stack, whose top is a multiple of 8, then comes back on the first one.
	.globl _start_on_stack
	.type _start_on_stack, @function
_start_on_stack:
	addiu	$6, $6, -32
	sw	$29, 24($6)
	sw	$31, 28($6)
	move	$29, $6
	move	$25, $4
	jalr	$25
	move	$4, $5
	lw	$31, 28($29)
	lw	$29, 24($29)
	jr	$31
	nop

	function ap_lcd_set_frame
	function lcd_set_frame
	function lcd_get_frame
	function delay_ms
	function lcd_get_bpp
	function lcd_get_cframe
	function lcd_flip
	function kbd_get_key
	function kbd_get_status
	function open_gui_key_msg
	function tv_get_openflag
	function tv_set_openflag
	function tv_get_closeflag
	function tv_set_closeflag
	function tv_disable_switch
	function tv_enable_switch
	function Read_Acc0
	function Memsic_SerialCommInit
	function Read_Acc
	function Custom_Memsic_test
	function Get_X
	function Get_Y
	function sys_judge_event
	function SysDisableBkLight
	function SysEnableShutDownPower
	function SysDisableCloseBkLight
	function _lcd_get_frame
	function _lcd_set_frame
	function _sys_judge_event
	function _kbd_get_status
	function _kbd_get_key
	function _waveout_open
	function _waveout_set_volume
	function jz_pm_pllconvert
	function strncasecmp
	function sys_get_ccpmp_config
	function vxGoHome
	function cmGetSysModel
	function cmGetSysVersion
	function fsys_fopen_flash
	function fsys_fclose_flash
	function get_dl_handle
	function get_game_vol
	function get_current_language
	function fsys_fopen
	function fsys_fclose
	function fsys_fread
	function fsys_remove
	function fsys_fwrite
	function fsys_fseek
	function fsys_ftell
	function fsys_feof
	function fsys_ferror
	function fsys_clearerr
	function fsys_findfirst
	function fsys_findnext
	function fsys_findclose
	function fsys_mkdir
	function fsys_rename
	function fsys_flush_cache
	function fsys_RefreshCache
	function fsys_fopenW
	function fsys_fcloseW
	function fsys_removeW
	function fsys_renameW
	function USB_Connect
	function USB_No_Connect
	function tv_open
	function tv_close
	function isTVON
	function pcm_ioctl
	function mdelay
	function HP_Mute_sw
	function pcm_can_write
	function waveout_open
	function waveout_close_at_once
	function waveout_write
	function waveout_close
	function waveout_can_write
	function waveout_set_volume
	function av_reg_object
	function av_unreg_object
	function av_queue_get
	function av_uft8_2_unicode
	function av_resize_packet
	function av_upper_4cc
	function av_begin_thread
	function av_end_thread
	function av_create_sem
	function av_wait_sem
	function av_wait_sem2
	function av_give_sem
	function av_destroy_sem
	function av_create_flag
	function av_wait_flag
	function av_give_flag
	function av_destroy_flag
	function av_delay
	function av_queue_init
	function av_queue_flush
	function av_queue_abort
	function av_queue_end
	function av_queue_put
	function dl_load
	function dl_free
	function dl_res_open
	function dl_res_get_size
	function dl_res_get_data
	function dl_res_close
	function dl_get_proc
	function memcpy
	function memset
	function abort
	function fprintf
	function fread
	function free
	function fseek
	function fwrite
	function malloc
	function printf
	function realloc
	function sprintf
	function sscanf
	function vsprintf
	function GUI_Exec
	function GUI_Lock
	function GUI_Unlock
	function GUI_TIMER_Create
	function GUI_TIMER_Delete
	function GUI_TIMER_SetPeriod
	function GUI_TIMER_Restart
	function LCD_Color2Index
	function LCD_GetXSize
	function LCD_GetYSize
	function WM_CreateWindow
	function WM_DeleteWindow
	function WM_SelectWindow
	function WM_DefaultProc
	function WM__SendMessage
	function WM_SetFocus
	function U8TOU32
	function __icache_invalidate_all
	function __dcache_writeback_all
	function LcdGetDisMode
	function free_irq
	function spin_lock_irqsave
	function spin_unlock_irqrestore
	function detect_clock
	function udelay
	function serial_putc
	function serial_puts
	function serial_getc
	function TaskMediaFunStop
	function StartSwTimer
	function GetTickCount
	function OSCPUSaveSR
	function OSCPURestoreSR
	function OSFlagPost
	function OSQCreate
	function OSSemDel
	function OSSemPend
	function OSSemPost
	function OSSemCreate
	function OSTaskCreate
	function OSTaskDel
	function OSTimeDly
	function OSTimeGet
	function U8TOU16
	function _tcscmp
	function _tcscpy
	function __to_unicode_le
	function __to_locale_ansi
	function udc_attached
