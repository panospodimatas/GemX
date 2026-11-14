# Locale::Maketext::Simple stand-in (Gem-X): Git for Windows' perl lacks the module, and
# OpenSSL's Configure reaches it through IPC::Cmd -> Params::Check.  Only loc() is needed:
# it fills [_1], [_2] ... with the arguments, untranslated.
package Locale::Maketext::Simple;
use strict;
sub import {
    my ($class, %args) = @_;
    my $caller = caller;
    no strict 'refs';
    *{"${caller}::loc"} = sub {
        my ($s, @a) = @_;
        $s =~ s/\[_(\d+)\]/defined $a[$1 - 1] ? $a[$1 - 1] : ''/ge;
        $s =~ s/\[[^\]]*\]//g;
        return $s;
    };
    *{"${caller}::loc_lang"} = sub { 1 };
}
1;
