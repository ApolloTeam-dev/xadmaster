#ifndef XADMASTER_COMPOSE_H
#define XADMASTER_COMPOSE_H

/*  Accents that are characters of their own in Unicode, as the Mac writes them
    in file names: a letter and the mark after it make one character of
    Latin-1.

    XAD library system for archive handling
    Copyright (C) 2026 Apollo Team

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.
*/

/* Returns 0 when Latin-1 has no such character */
static xadUINT32 compose(xadUINT32 letter, xadUINT32 mark)
{
  static const xadUINT8 letters[] = "AEIOUaeiouNnYy";
  static const xadUINT8 table[5][15] = {
    "\xC0\xC8\xCC\xD2\xD9\xE0\xE8\xEC\xF2\xF9",                 /* grave */
    "\xC1\xC9\xCD\xD3\xDA\xE1\xE9\xED\xF3\xFA\0\0\xDD\xFD",     /* acute */
    "\xC2\xCA\xCE\xD4\xDB\xE2\xEA\xEE\xF4\xFB",                 /* circumflex */
    "\xC3\0\0\xD5\0\xE3\0\0\xF5\0\xD1\xF1",                     /* tilde */
    "\xC4\xCB\xCF\xD6\xDC\xE4\xEB\xEF\xF6\xFC\0\0\0\xFF"        /* diaeresis */
  };
  xadUINT32 i;

  if(mark < 0x300 || mark > 0x327 || letter > 'z')
    return 0;
  if(mark == 0x30A) /* ring */
    return letter == 'A' ? 0xC5 : letter == 'a' ? 0xE5 : 0;
  if(mark == 0x327) /* cedilla */
    return letter == 'C' ? 0xC7 : letter == 'c' ? 0xE7 : 0;
  if(mark == 0x308)
    mark = 4;
  else if((mark -= 0x300) > 3)
    return 0;
  for(i = 0; letters[i] && letters[i] != letter; ++i)
    ;
  return letters[i] ? table[mark][i] : 0;
}

#endif /* XADMASTER_COMPOSE_H */
