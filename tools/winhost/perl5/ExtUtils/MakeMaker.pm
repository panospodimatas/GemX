# ExtUtils::MakeMaker stand-in (Gem-X): Git for Windows' perl lacks it; IPC::Cmd's can_run (used
# by OpenSSL's Configure) only needs MM->maybe_command.
package ExtUtils::MakeMaker;
our $VERSION = '7.70';
package MM;
sub maybe_command {
    my ($self, $file) = @_;
    return $file if -f $file && -x _;
    for my $ext ('.exe', '.com', '.bat', '.cmd') {
        return "$file$ext" if -f "$file$ext";
    }
    return;
}
1;
