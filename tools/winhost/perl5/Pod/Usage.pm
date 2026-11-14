# Pod::Usage stand-in (Gem-X): Git for Windows' perl lacks it; OpenSSL's configdata.pm only
# imports pod2usage for its --help.
package Pod::Usage;
use strict;
use Exporter 'import';
our @EXPORT = qw(pod2usage);
sub pod2usage { my %a = @_ == 1 ? (-exitval => $_[0]) : @_; print STDERR "see the script's documentation\n"; exit($a{-exitval} // 2); }
1;
