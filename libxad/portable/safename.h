#ifndef XADMASTER_SAFENAME_H
#define XADMASTER_SAFENAME_H

/*  Names in archives that point outside the drawer you unpack to.
    For the library and for the tools that build paths themselves.

    AmigaDOS: ':' names a volume or an assign ("SYS:x", ":x" is the root), and
    every '/' without a name before it goes one drawer up ("/x", "a///x").
    ".." is an ordinary name on most Amiga file systems, but not on all, and it
    is the parent everywhere else. So it counts as the parent here. A '\' is
    an ordinary character on the Amiga and a separator for Windows: the name
    has to be good both ways.

    "a..b", "...", "./x", "a/../b" and "a//b" stay inside and are good. */

static int xadNameLeaves(const unsigned char *n, unsigned char sep)
{
  const unsigned char *s;
  long depth = 0;
  int up = 1; /* an empty part before '/' goes up, not one after a '\' */

  while(*n)
  {
    for(s = n; *n && *n != '/' && *n != sep; ++n)
    {
      if(*n == ':')
        return 1;
    }
    if(n == s)
    {
      if(*n == '/' && up)
        --depth;
    }
    else if(*s != '.' || (n - s) > 2 || (n - s == 2 && s[1] != '.'))
      ++depth;
    else if(n - s == 2)
      --depth;
    if(depth < 0)
      return 1;
    up = (*n == '/');
    if(*n)
      ++n;
  }
  return 0;
}

static int xadBadName(const unsigned char *name)
{
  return name && (xadNameLeaves(name, '/') || xadNameLeaves(name, '\\'));
}

#endif /* XADMASTER_SAFENAME_H */
