#pragma once
#include <iostream>
#include <memory>
#include <boost/asio.hpp>
using boost::asio::ip::tcp;


class Session : public std::enable_shared_from_this<Session> {
public:
    Session(boost::asio::io_context& io_context) : socket_(io_context) {}
    virtual ~Session() {}

    void start() {
        doRead();
        std::string message = "Hello from client11111111111111111!";
        auto self(shared_from_this());
        boost::asio::async_write(socket_, boost::asio::buffer("welcome"),
            [this, self](boost::system::error_code ec, std::size_t /*length*/)
            {
                if (!ec) {
                    // 성공적으로 메시지를 보냈을 경우 처리할 코드를 여기에 추가합니다.
                    std::cout << "Message sent successfully!" << std::endl;
                }
                else {

                    if (socket_.is_open() == true)
                    {

                        std::cerr << "sock:  " << socket_.is_open() << std::endl;
                    }

                    // 메시지 보내기에 실패한 경우 처리할 코드를 여기에 추가합니다.
                    std::cerr << "Failed to send message: " << ec.message() << std::endl;
                }
            });
    }

private:
    void doRead() {
        auto self(shared_from_this());
        socket_.async_read_some(boost::asio::buffer(data_, max_length),
            [this, self](boost::system::error_code ec, std::size_t length) {
                if (!ec) {
                    std::cout << "Received: " << std::string(data_, length) << std::endl;
                    doRead();
                }
                else {

                    if (socket_.is_open() == false)
                        std::cerr << "sock: closed " << socket_.is_open() << std::endl;

                    // 메시지 보내기에 실패한 경우 처리할 코드를 여기에 추가합니다.
                    std::cerr << "Failed to send message: " << ec.message() << std::endl;
                }
            });
    }

    tcp::socket socket_;
    enum { max_length = 1024 };
    char data_[max_length];
};


class TestClient
{
public:
    TestClient();

    TestClient(boost::asio::io_context& io_context, const std::string& server_address, short port)
        : io_context_(io_context), socket_(io_context) , timer_(io_context)
    {
        tcp::resolver resolver(io_context);
        auto endpoints = resolver.resolve(server_address, std::to_string(port));
        boost::asio::connect(socket_, endpoints);

        timer_.expires_from_now(boost::posix_time::seconds(10));
        timer_.async_wait(std::bind(&TestClient::handleTimer, this, std::placeholders::_1));
    }
    ~TestClient() {}
    void start();
    void handleTimer(const boost::system::error_code& error);

private:
    boost::asio::io_context& io_context_;
    tcp::socket socket_;
    boost::asio::deadline_timer timer_;
    std::vector<std::shared_ptr<Session>> sessions_;
};

