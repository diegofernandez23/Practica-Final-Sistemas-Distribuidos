struct log_data {
    string user<256>;
    string operation<256>;
    string filename<256>;
};

program LOG_OP_PROG {
    
    version LOG_OP_VERS {

        void log_operation(log_data) = 1;

    } = 1;

} = 0x20a043f1;