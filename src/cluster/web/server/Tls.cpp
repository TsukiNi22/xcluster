/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Tls.cpp

File Description:
##  The web access: the certificates and TLS
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/Attachments.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/session/Origin.hpp"
#include "cluster/desktop/Icons.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/Templates.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/ui/Simple.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/app/Apk.hpp"
#include "cluster/web/Web.hpp"
#ifdef CLUSTER_TLS
    #include <openssl/x509.h>
    #include <openssl/ssl.h>
    #include <openssl/pem.h>
    #include <openssl/err.h>
    #include <openssl/evp.h>
#endif
#include "cluster/web/server/WebShared.hpp"
#include <netinet/tcp.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <ifaddrs.h>
#include <unistd.h>
#include <net/if.h>
#include <iterator>
#include <fcntl.h>
#include <cstring>
#include <sstream>
#include <fstream>
#include <cctype>
#include <poll.h>
#include <atomic>
#include <random>
#include <chrono>
#include <array>
#include <mutex>
#include <set>
#include <map>

    _cold static int sni_(SSL* ssl, int*, void* arg)
    {
        // the name of the tailnet asked (SNI): its real certificate (Let's Encrypt); any other name / address: the one of the
        // authority of this computer
        const cluster::WebSniView* sni = static_cast<const cluster::WebSniView*>(arg);
        const char* asked = ::SSL_get_servername(ssl, TLSEXT_NAMETYPE_host_name);
        void* context = sni->context->load();
        if (asked != nullptr && context != nullptr && cluster::lower(asked) == *sni->name) (void)::SSL_set_SSL_CTX(ssl, static_cast<SSL_CTX*>(context));
        return SSL_TLSEXT_ERR_OK;
    }

_cold void cluster::Web::certWhy_(const std::string& why)
{
    std::lock_guard<std::mutex> lock(this->_mutex); // written by the thread of the certificate, read by the status of the interfaces
    this->_certWhy = why;
}

_cold std::string cluster::Web::certWhy_(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_certWhy;
}

_cold void cluster::Web::tailnetCert_(void)
{
    // tailscale cert: a real certificate of <computer>.<tailnet>.ts.net (Let's Encrypt, renewed by tailscale), swapped in
    // without closing the port; not got: why (this user not allowed, the HTTPS certificates of the tailnet off)
    #ifdef CLUSTER_TLS
        if (this->_sni.name.empty() || !cluster::has_command("tailscale")) return;
        const std::filesystem::path dir = cluster::config_dir() / "web";
        const std::filesystem::path cert = dir / "tailnet-cert.pem";
        const std::filesystem::path key = dir / "tailnet-key.pem";
        cluster::busy_step("its real certificate from the tailnet (tailscale cert " + this->_sni.name + ", Let's Encrypt)");
        const cluster::Captured got = cluster::capture({"tailscale", "cert", "--cert-file", cert.string(), "--key-file", key.string(), this->_sni.name}, "", 120);
        ::chmod(key.c_str(), S_IRUSR | S_IWUSR);
        for (const std::string& line: cluster::split(got.out, '\n'))
            cluster::busy_log(line);
        this->_sniAt = cluster::now();
        if (got.code != 0) {
            const std::string out = cluster::lower(got.out);
            this->certWhy_(out.find("access denied") != std::string::npos || out.find("operator") != std::string::npos || out.find("permission") != std::string::npos
                ? "this user may not ask tailscale for certificates: allow it once (Services › Outside › Allow tailscale certificates: tailscale set --operator="
                    + std::string(std::getenv("USER") != nullptr ? std::getenv("USER") : "you") + ")"
                : out.find("https") != std::string::npos || out.find("not enabled") != std::string::npos || out.find("support") != std::string::npos
                ? "the HTTPS certificates of your tailnet are off: turn them on (login.tailscale.com › DNS › HTTPS Certificates)"
                : "tailscale cert: " + cluster::one_line(got.out, 200));
            return;
        }
        SSL_CTX* context = ::SSL_CTX_new(::TLS_server_method());
        if (context == nullptr) return;
        (void)::SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION);
        (void)::SSL_CTX_set_options(context, SSL_OP_NO_RENEGOTIATION | SSL_OP_CIPHER_SERVER_PREFERENCE);
        if (::SSL_CTX_use_certificate_chain_file(context, cert.c_str()) != 1 || ::SSL_CTX_use_PrivateKey_file(context, key.c_str(), SSL_FILETYPE_PEM) != 1) {
            ::SSL_CTX_free(context);
            this->certWhy_("the certificate of the tailnet unreadable (" + cluster::short_path(dir.string()) + ")");
            return;
        }
        this->certWhy_("");
        // the old one: freed once its connections end (their SSL hold it)
        if (void* old = this->_sni.context.exchange(context)) ::SSL_CTX_free(static_cast<SSL_CTX*>(old));
    #endif
}

_cold void cluster::Web::certAsync_(void)
{
    // the real certificate of the tailnet got apart (tailscale cert waits for Let's Encrypt: seconds, a minute): the page
    // served meanwhile with the authority of this computer; its popup, its failure told (Retry: again)
    if (this->_sni.name.empty() || !cluster::has_command("tailscale") || this->_certBusy.exchange(true)) return;
    if (this->_certThread.joinable()) this->_certThread.join();
    this->_certThread = cluster::guarded([this]() {
        cluster::Busy busy(this->_manager, "The real certificate of the tailnet (" + this->_sni.name + ")");
        this->tailnetCert_();
        const std::string why = this->certWhy_();
        busy.end(why.empty(), why.empty() ? "served to " + this->_sni.name + " (no browser warning)" : why);
        if (!why.empty())
            (void)this->_manager.fail("Get the real certificate of the tailnet (no browser warning)", "tailscale cert", why, [this]() {this->certAsync_();});
        this->_certBusy = false;
    });
}

_cold std::string cluster::Web::tls_(void)
{
    // a self-signed certificate made once (config folder / web, its key 0600): the browser asks to accept it the first
    // time; its SHA-256 shown here to compare with the one of the browser
    #ifdef CLUSTER_TLS
        const std::filesystem::path dir = cluster::config_dir() / "web";
        const std::filesystem::path cert = dir / "cert.pem";
        const std::filesystem::path key = dir / "key.pem";
        const std::filesystem::path ca = dir / "ca.pem";
        const std::filesystem::path caKey = dir / "ca-key.pem";
        const std::filesystem::path names = dir / "cert-names.txt"; // the names the certificate was made for
        std::error_code error;
        std::filesystem::create_directories(dir, error);
        ::chmod(dir.c_str(), S_IRWXU);
        // a CN is 64 characters at most (openssl refuses more): a long host name (a reverse DNS name given by the network) cut, the
        // short name (before its first dot) in the authority; the full names stay in the subjectAltName
        const std::function<std::string(const std::string&)> cn = [](const std::string& text) {return text.substr(0, 64);};
        // the authority of this computer: made once (trusted once per device, it stays), limited to the DNS names of this computer
        // (ca-names.txt; one made before has no limit and is kept). Made again when it ends, or a name set for the outside is out of
        // its limits; the addresses are not limited (they change with the network)
        const std::filesystem::path caNames = dir / "ca-names.txt";
        const std::function<bool(const std::string&)> isName = [](const std::string& text) {
            in_addr four{};
            in6_addr six{};
            return !text.empty() && ::inet_pton(AF_INET, text.c_str(), &four) != 1 && ::inet_pton(AF_INET6, text.c_str(), &six) != 1;
        };
        std::vector<std::string> allowed;
        std::ifstream limits(caNames);
        for (std::string line; std::getline(limits, line);)
            if (!line.empty()) allowed.push_back(line);
        const std::function<bool(const std::string&)> covered = [&allowed](const std::string& name) {
            const std::string low = cluster::lower(name);
            return allowed.empty() || std::any_of(allowed.begin(), allowed.end(), [&low](const std::string& a) {return low == a || low.ends_with("." + a);});
        };
        const bool outOfLimits = std::any_of(this->_remoteNames.begin(), this->_remoteNames.end(), [&isName, &covered](const std::string& name) {
            return isName(name) && !covered(name);
        });
        const bool over = std::filesystem::exists(ca) && cluster::capture({"openssl", "x509", "-checkend", std::to_string(30 * 86400), "-noout", "-in", ca.string()}, "", 10).code == 1;
        if (!std::filesystem::exists(ca) || !std::filesystem::exists(caKey) || outOfLimits || over) {
            std::array<char, 256> own{};
            (void)::gethostname(own.data(), own.size() - 1);
            const std::string host = own[0] != '\0' ? std::string(own.data()).substr(0, std::string(own.data()).find('.')) : "this computer";
            allowed = {"localhost", "local", "ts.net"};
            if (own[0] != '\0') allowed.push_back(cluster::lower(own.data()));
            for (const std::string& name: this->_remoteNames)
                if (isName(name) && !covered(name)) allowed.push_back(cluster::lower(name));
            std::string constraints = "nameConstraints=critical";
            for (const std::string& name: allowed)
                constraints += ",permitted;DNS:" + name;
            std::filesystem::remove(caNames, error);
            const cluster::Captured made = cluster::capture({"openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
                "-days", "1825", "-subj", "/O=xcluster/CN=" + cn("xcluster on " + host),
                "-addext", "basicConstraints=critical,CA:TRUE,pathlen:0", "-addext", "keyUsage=critical,keyCertSign,cRLSign", "-addext", constraints,
                "-keyout", caKey.string(), "-out", ca.string()}, "", 30);
            ::chmod(caKey.c_str(), S_IRUSR | S_IWUSR);
            if (made.code != 0) return "openssl could not make its authority: " + cluster::one_line(made.out, 160);
            std::ofstream out(caNames);
            for (const std::string& name: allowed)
                out << name << "\n";
            std::filesystem::remove(cert, error); // the one of the former authority: signed by this one now
        }
        // the certificate of the server: every address of this computer, signed by the authority; made again when they
        // change or 30 days before its end (397 days: what the browsers accept)
        std::array<char, 256> own{};
        (void)::gethostname(own.data(), own.size() - 1);
        std::string wanted = "IP:127.0.0.1,DNS:localhost";
        for (const std::string& address: cluster::web_detail::lan_addresses_())
            wanted += ",IP:" + address;
        // a host name given by another network, out of the limits of the authority: left out (the whole certificate refused else)
        if (own[0] != '\0' && covered(own.data())) wanted += ",DNS:" + std::string(own.data());
        if (own[0] != '\0' && covered(std::string(own.data()) + ".local")) wanted += ",DNS:" + std::string(own.data()) + ".local";
        for (const std::string& name: this->_remoteNames) { // reached from outside: by these names too
            in_addr address{};
            const std::string entry = (::inet_pton(AF_INET, name.c_str(), &address) == 1 ? "IP:" : "DNS:") + name;
            if (("," + wanted + ",").find("," + entry + ",") == std::string::npos) wanted += "," + entry;
        }
        std::ifstream in(names);
        const std::string made((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const bool ending = cluster::capture({"openssl", "x509", "-checkend", std::to_string(30 * 86400), "-noout", "-in", cert.string()}, "", 10).code != 0;
        if (!std::filesystem::exists(cert) || !std::filesystem::exists(key) || made != wanted || ending) {
            const std::filesystem::path request = dir / "cert.csr";
            const std::filesystem::path extensions = dir / "cert.ext";
            std::ofstream(extensions) << "basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\nsubjectAltName=" << wanted << "\n";
            const cluster::Captured req = cluster::capture({"openssl", "req", "-new", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
                "-subj", "/O=xcluster/CN=" + cn(own[0] != '\0' ? own.data() : "xcluster"), "-keyout", key.string(), "-out", request.string()}, "", 30);
            ::chmod(key.c_str(), S_IRUSR | S_IWUSR);
            const cluster::Captured sign = req.code != 0 ? req : cluster::capture({"openssl", "x509", "-req", "-in", request.string(), "-CA", ca.string(), "-CAkey",
                caKey.string(), "-CAcreateserial", "-days", "397", "-sha256", "-extfile", extensions.string(), "-out", cert.string()}, "", 30);
            std::filesystem::remove(request, error);
            std::filesystem::remove(extensions, error);
            if (sign.code != 0) return "openssl could not make its certificate: " + cluster::one_line(sign.out, 160);
            std::ofstream(names) << wanted;
        }
        SSL_CTX* context = ::SSL_CTX_new(::TLS_server_method());
        if (context == nullptr) return "OpenSSL";
        (void)::SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION);
        (void)::SSL_CTX_set_options(context, SSL_OP_NO_RENEGOTIATION | SSL_OP_CIPHER_SERVER_PREFERENCE);
        if (::SSL_CTX_use_certificate_chain_file(context, cert.c_str()) != 1 || ::SSL_CTX_use_PrivateKey_file(context, key.c_str(), SSL_FILETYPE_PEM) != 1) {
            ::SSL_CTX_free(context);
            std::filesystem::remove(cert, error);   // made again at the next opening
            std::filesystem::remove(key, error);
            return "its certificate unreadable (" + cluster::short_path(dir.string()) + "), made again at the next opening";
        }
        std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
        unsigned int size = 0;
        std::string fingerprint;
        if (::X509_digest(::SSL_CTX_get0_certificate(context), ::EVP_sha256(), digest.data(), &size) == 1)
            for (unsigned int i = 0; i < size; ++i) {
                static const char* hex = "0123456789ABCDEF";
                fingerprint += std::string(i ? ":" : "") + hex[digest[i] >> 4] + hex[digest[i] & 15];
            }
        this->_fingerprint = fingerprint;
        this->_tls = context;
        // reached by tailscale: its real certificate too, served to its name (SNI)
        this->_sniView = {&this->_sni.context, &this->_sni.name};
        ::SSL_CTX_set_tlsext_servername_callback(context, sni_);
        ::SSL_CTX_set_tlsext_servername_arg(context, &this->_sniView);
        this->certAsync_();
        return "";
    #else
        return "not built with OpenSSL";
    #endif
}
