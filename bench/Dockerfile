# Compilateurs et outils du banc de mesure. L'image est construite par run.sh.
FROM debian:bookworm-slim

RUN apt-get update \
	&& apt-get install -y --no-install-recommends \
		bzip2 ca-certificates curl g++-mipsel-linux-gnu gcc gcc-mipsel-linux-gnu libc6-dev make patch qemu-user \
	&& rm -rf /var/lib/apt/lists/*

# Toolchain officielle du SDK (GCC 4.1.2) : des programmes 32 bits pour Linux x86, sans dépendances
ENV MIPSTOOLS=/opt/mipsel-4.1.2-nopic
RUN curl -fsSL -o /tmp/toolchain.tar.bz2 \
		https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2 \
	&& echo "c07fe5efcd7d3558ae4696148e4fed835b593f77  /tmp/toolchain.tar.bz2" | sha1sum -c - \
	&& tar -xjf /tmp/toolchain.tar.bz2 -C /opt --no-same-owner \
	&& rm /tmp/toolchain.tar.bz2
ENV PATH=$MIPSTOOLS/bin:$PATH
