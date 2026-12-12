//MoonOS
//aka Project Lunar

//Shhhh...
// Please don't delete LICENSE.txt and/or TRADEMARK.md, doing so will expose
// MoonOS to potential content thieves...

//Under Construction
//Why are there so much comments?
//tf am I doing with all these comments?
#include <stdint.h>

#define IDT_ENTRIES 256
#define KEYBOARD_IRQ_VECTOR 0x21
#define KEY_BUFFER_SIZE 128

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t type_attributes;
    uint16_t offset_high;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[IDT_ENTRIES];
static volatile char key_buffer[KEY_BUFFER_SIZE];
static volatile uint8_t key_buffer_read;
static volatile uint8_t key_buffer_write;
static volatile uint8_t left_shift_pressed;
static volatile uint8_t right_shift_pressed;
static volatile uint8_t caps_lock_on;
static uint8_t extended_scancode;

static const char scancode_to_ascii[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' '
};

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_wait(void) {
    outb(0x80, 0);
}

static void send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);
}

static void set_idt_gate(uint8_t vector, void (*handler)(void)) {
    uint32_t address = (uint32_t)(uintptr_t)handler;
    idt[vector].offset_low = (uint16_t)address;
    idt[vector].selector = 0x08;
    idt[vector].zero = 0;
    idt[vector].type_attributes = 0x8E;
    idt[vector].offset_high = (uint16_t)(address >> 16);
}

static void keyboard_irq_handler(void) {
    uint8_t scancode = inb(0x60);

    if (scancode == 0xE0) {
        extended_scancode = 1;
        send_eoi(1);
        return;
    }
    if (extended_scancode) {
        extended_scancode = 0;
        send_eoi(1);
        return;
    }

    uint8_t released = scancode & 0x80;
    uint8_t key = scancode & 0x7F;

    if (key == 0x2A) {
        left_shift_pressed = !released;
    } else if (key == 0x36) {
        right_shift_pressed = !released;
    } else if (key == 0x3A && !released) {
        caps_lock_on = !caps_lock_on;
    } else if (!released && key < sizeof(scancode_to_ascii)) {
        char c = scancode_to_ascii[key];
        uint8_t shift_pressed = left_shift_pressed || right_shift_pressed;

        if (c >= 'a' && c <= 'z') {
            if (shift_pressed != caps_lock_on) {
                c = (char)(c - 'a' + 'A');
            }
        } else if (shift_pressed) {
            switch (c) {
                case '1': c = '!'; break;
                case '2': c = '@'; break;
                case '3': c = '#'; break;
                case '4': c = '$'; break;
                case '5': c = '%'; break;
                case '6': c = '^'; break;
                case '7': c = '&'; break;
                case '8': c = '*'; break;
                case '9': c = '('; break;
                case '0': c = ')'; break;
                case '-': c = '_'; break;
                case '=': c = '+'; break;
                case '[': c = '{'; break;
                case ']': c = '}'; break;
                case ';': c = ':'; break;
                case '\'': c = '"'; break;
                case '`': c = '~'; break;
                case '\\': c = '|'; break;
                case ',': c = '<'; break;
                case '.': c = '>'; break;
                case '/': c = '?'; break;
            }
        }

        if (c != 0) {
            uint8_t next = (uint8_t)((key_buffer_write + 1) % KEY_BUFFER_SIZE);
            if (next != key_buffer_read) {
                key_buffer[key_buffer_write] = c;
                key_buffer_write = next;
            }
        }
    }

    send_eoi(1);
}

__attribute__((naked)) static void keyboard_irq_stub(void) {
    __asm__ volatile (
        "pusha\n"
        "cld\n"
        "call keyboard_irq_handler\n"
        "popa\n"
        "iret\n"
    );
}

static void initialize_keyboard(void) {
    struct idt_pointer idtr = {
        .limit = sizeof(idt) - 1,
        .base = (uint32_t)(uintptr_t)idt
    };

    set_idt_gate(KEYBOARD_IRQ_VECTOR, keyboard_irq_stub);
    __asm__ volatile ("lidt %0" : : "m"(idtr));

    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);

    outb(0x20, 0x11);
    io_wait();
    outb(0xA0, 0x11);
    io_wait();
    outb(0x21, 0x20);
    io_wait();
    outb(0xA1, 0x28);
    io_wait();
    outb(0x21, 0x04);
    io_wait();
    outb(0xA1, 0x02);
    io_wait();
    outb(0x21, 0x01);
    io_wait();
    outb(0xA1, 0x01);
    io_wait();

    outb(0x21, 0xFD);
    outb(0xA1, 0xFF);
    __asm__ volatile ("sti");
}

int keyboard_read_char(void) {
    if (key_buffer_read == key_buffer_write) {
        return -1;
    }

    char c = key_buffer[key_buffer_read];
    key_buffer_read = (uint8_t)((key_buffer_read + 1) % KEY_BUFFER_SIZE);
    return (unsigned char)c;
}

__attribute__((section(".text.startup"))) void kernel_main(void) {
    volatile unsigned char *vga = (volatile unsigned char *)0xA0000;

    //for (unsigned int i = 0; i < 320 * 200; i++) {
    //    vga[i] = 0;  // palette index 0 (typically black)
    //}

    initialize_keyboard();
    for (;;) {
        __asm__ volatile ("hlt");
    }
}