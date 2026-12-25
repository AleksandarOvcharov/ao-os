#ifndef USER_H
#define USER_H

#include <stdint.h>

/* Users (kernel/user/), kept in /etc/users. Without that file there are none: whoever starts the computer is user 0,
 * "root", and is not asked for anything. They need ext4, since FAT cannot say whose a file is. */
#define USER_NAME 20                    /* with the 0 at its end */
#define USER_HOMES "/home"

int users_exist(void);
int user_check(const char* name, const char* password, uint32_t* user);     /* 0 if that is the password, which takes a moment */
int user_set(const char* name, const char* password, uint32_t* user);       /* a new one, or a new password */
int user_disable(const char* name);     /* nobody can log in with it; its name and number are not used for another */
/* The n-th, or -1. */
int user_at(int n, char name[USER_NAME], uint32_t* user, int* enabled);
int user_number(const char* name, uint32_t* user);
int user_name_ok(const char* name);
void user_name(uint32_t user, char name[USER_NAME]);    /* its number, if it has none here */

void login(void);                       /* if there are users: waits until one has logged in in the first terminal */
int ask_line(const char* question, char* out, int max, int hidden);         /* 0, or -1: its terminal closes */

#endif
