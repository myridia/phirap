#ifndef PHIRAP_SPELL_H
#define PHIRAP_SPELL_H

#define CAL_SPELL_LANGUAGES 3

int cal_spell_available(void);

const char *cal_spell_name(unsigned int language);

const char *cal_spell_package(unsigned int language);

int cal_spell_installed(unsigned int language);

void cal_spell_choose(unsigned int languages);

void cal_spell_enable(void *native_view);

#endif
