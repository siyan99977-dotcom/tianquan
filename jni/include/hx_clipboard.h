#pragma once
#include "hx_clipboard_dex.h"
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <signal.h>
#include <fcntl.h>
#include <string>
#include <chrono>
#include <thread>
#include <vector>
#include <cstring>
#include <cerrno>
#include <cstdio>
#include <cstdlib>

// Run only on the explicit Verify tap; never poll the user's clipboard.
static bool hx_read_clipboard(std::string &key, std::string &error) {
    error="Clipboard helper setup failed";
    char path[]="/data/local/tmp/hxclip-XXXXXX";
    int fd=mkstemp(path);
    if(fd<0) return false;
    size_t offset=0;
    while(offset<hx_clipboard_dex_len) {
        ssize_t n=write(fd,hx_clipboard_dex+offset,hx_clipboard_dex_len-offset);
        if(n<=0) {close(fd);unlink(path);return false;}
        offset+=n;
    }
    // ART requires dex files loaded by app_process to be read-only.
    if(fchmod(fd,0444)!=0) {close(fd);unlink(path);return false;}
    close(fd);
    char logpath[]="/data/local/tmp/hxclip-log-XXXXXX";
    int logfd=mkstemp(logpath);
    if(logfd<0) {unlink(path);return false;}
    unlink(logpath);
    // Preserve BOOTCLASSPATH, ANDROID_ART_ROOT and other device-specific VM
    // settings. Replacing the whole environment prevents ART from starting.
    std::string classpath=std::string("CLASSPATH=")+path;
    std::vector<char*> env;
    for(char **p=environ;*p;++p)
        if(std::strncmp(*p,"CLASSPATH=",10)!=0) env.push_back(*p);
    env.push_back(const_cast<char*>(classpath.c_str()));
    env.push_back(nullptr);
    int channel[2];
    if(pipe(channel)!=0) {close(logfd);unlink(path);return false;}
    pid_t pid=fork();
    if(pid==0) {
        close(channel[0]);
        dup2(channel[1],STDOUT_FILENO);close(channel[1]);
        dup2(logfd,STDERR_FILENO);close(logfd);
        if(setgid(2000)!=0 || setuid(2000)!=0) {
            static const char msg[]="HXCLIP: Cannot assume Android shell UID\n";
            write(STDERR_FILENO,msg,sizeof(msg)-1);_exit(3);
        }
        char* const argv[]={const_cast<char*>("app_process"),const_cast<char*>("/system/bin"),const_cast<char*>("HxClipboard"),nullptr};
        execve("/system/bin/app_process",argv,env.data());
        static const char msg[]="HXCLIP: Cannot execute /system/bin/app_process\n";
        write(STDERR_FILENO,msg,sizeof(msg)-1);_exit(3);
    }
    close(channel[1]);
    if(pid<0) {close(logfd);close(channel[0]);unlink(path);return false;}
    int status=0;bool finished=false;
    for(int i=0;i<80;++i) {
        if(waitpid(pid,&status,WNOHANG)==pid) {finished=true;break;}
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if(!finished) {kill(pid,SIGKILL);waitpid(pid,&status,0);}
    char buffer[102]{};
    ssize_t n=read(channel[0],buffer,sizeof(buffer));
    close(channel[0]);unlink(path);
    char diagnostic[2049]{};
    ssize_t loglen=pread(logfd,diagnostic,sizeof(diagnostic)-1,0);
    close(logfd);
    if(!finished || !WIFEXITED(status) || WEXITSTATUS(status)!=0 || n<6 || n>100) {
        error=!finished?"Clipboard helper timed out":
            loglen>0?std::string(diagnostic,static_cast<size_t>(loglen)):
            "Clipboard helper failed (exit="+std::to_string(WIFEXITED(status)?WEXITSTATUS(status):-1)+")";
        return false;
    }
    key.assign(buffer,static_cast<size_t>(n));
    return key.find_first_of("\r\n")==std::string::npos;
}
