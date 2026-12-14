FROM gcc:14-bookworm

WORKDIR /app

COPY . .

RUN make all && make test

CMD ["./build/shop", "./build/plugins/libdiscount_plugin.so"]
